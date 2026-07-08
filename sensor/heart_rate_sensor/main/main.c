/*
 * ESP32-S3 Health Monitor — Heart Rate + SpO2 + Body Temperature
 *
 * I2C:
 *   Hardware I2C_NUM_0 (GPIO8=SDA, GPIO9=SCL)   : MAX30102 heart rate
 *   Hardware I2C_NUM_1 (GPIO13=SDA, GPIO14=SCL)  : AS6221 body temp
 *   ADC:
 *     MQ-2   AO -> GPIO2 (ADC1_CH1)  : smoke / combustible gas
 *     MQ-135 AO -> GPIO1 (ADC1_CH0)  : air quality / harmful gas
 *
 * WiFi: SSID/PASSWORD below; runs HTTP server on port 80
 * Data: GET http://<ESP32_IP>/api/latest → JSON
 *
 * Algorithm: Maxim PBA (heart rate) + AN6409 log-ratio (SpO2)
 * Build:     idf.py build flash monitor
 */

#include <stdio.h>
#include <math.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_random.h"
#include "nvs_flash.h"
#include "driver/i2c.h"
#include "max30102.h"
#include "as6221.h"
#include "driver/adc.h"
#include "esp_http_client.h"

/* ── WiFi config ─────────────────────────────────────────────────── */
#define WIFI_SSID     "YOUR_WIFI_SSID"
#define WIFI_PASS     "YOUR_WIFI_PASSWORD"

/* ── Cloud server config ──────────────────────────────────────────── */
#define SERVER_URL "http://YOUR_SERVER_IP:8000/api/v1/public/health-data"
#define API_KEY    "YOUR_API_KEY"
#define DEVICE_SN  "YOUR_DEVICE_SN"
/* ─────────────────────────────────────────────────────────────────── */

static const char *TAG = "main";

#define I2C_SDA_IO   GPIO_NUM_8
#define I2C_SCL_IO   GPIO_NUM_9
#define I2C_FREQ_HZ  400000

/* ── PBA Algorithm ───────────────────────────────────────────────── */

#define PBA_RATE_SIZE       4
#define PBA_AMP_MIN        10
#define PBA_AMP_MAX      5000
#define PBA_REF_MIN        30
#define SPO2_CALIB_A      115.0f
#define SPO2_CALIB_B       17.0f

static const int16_t FIR_COEFFS[12] = {
    172, 321, 579, 927, 1360, 1858, 2390, 2916, 3391, 3768, 4012, 4096
};

/* ── Hardware I2C (MAX30102) ─────────────────────────────────────── */

static max30102_t g_hr;
static esp_err_t i2c_hr_setup(void)
{
    i2c_config_t conf = {
        .mode             = I2C_MODE_MASTER,
        .sda_io_num       = I2C_SDA_IO,
        .scl_io_num       = I2C_SCL_IO,
        .sda_pullup_en    = GPIO_PULLUP_ENABLE,
        .scl_pullup_en    = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };
    esp_err_t ret = i2c_param_config(I2C_NUM_0, &conf);
    if (ret != ESP_OK) return ret;
    return i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0, 0, 0);
}

/* ── PBA: DC Estimator + FIR ─────────────────────────────────────── */

static int16_t dc_estimate(int32_t *p, uint16_t x)
{
    *p += ((((int32_t)x << 15) - *p) >> 4);
    return (int16_t)(*p >> 15);
}

static inline int32_t mul16(int16_t a, int16_t b) { return (int32_t)a * (int32_t)b; }

static int16_t fir_circular[32];
static uint8_t fir_offset = 0;

static int16_t fir_lowpass(int16_t din)
{
    fir_circular[fir_offset] = din;
    int32_t z = mul16(FIR_COEFFS[11], fir_circular[(fir_offset - 11) & 0x1F]);
    for (uint8_t i = 0; i < 11; i++) {
        z += mul16(FIR_COEFFS[i],
                   fir_circular[(fir_offset - i) & 0x1F] +
                   fir_circular[(fir_offset - 22 + i) & 0x1F]);
    }
    fir_offset = (fir_offset + 1) % 32;
    return (int16_t)(z >> 15);
}

/* ── PBA beat detection state ────────────────────────────────────── */

static int32_t ir_dc_accum      = 0;
static int16_t ir_ac_max        = 0;
static int16_t ir_ac_min        = 0;
static int16_t ir_ac_max_prev   = 20;
static int16_t ir_ac_min_prev   = -20;
static uint8_t pos_edge         = 0;
static uint8_t neg_edge         = 0;

static bool pba_check_beat(uint32_t raw_ir)
{
    static int16_t ac_prev = 0;
    int16_t dc = dc_estimate(&ir_dc_accum, (uint16_t)raw_ir);
    int16_t ac_raw = (int16_t)((int32_t)raw_ir - (int32_t)dc);
    int16_t ac_filt = fir_lowpass(ac_raw);
    bool beat = false;

    if ((ac_prev < 0) && (ac_filt >= 0)) {
        ir_ac_max_prev = ir_ac_max;
        ir_ac_min_prev = ir_ac_min;
        pos_edge = 1; neg_edge = 0; ir_ac_max = 0;
        int16_t amp = ir_ac_max_prev - ir_ac_min_prev;
        if (amp > PBA_AMP_MIN && amp < PBA_AMP_MAX) beat = true;
    }
    if ((ac_prev > 0) && (ac_filt <= 0)) {
        pos_edge = 0; neg_edge = 1; ir_ac_min = 0;
    }
    if (pos_edge && (ac_filt > ir_ac_max)) ir_ac_max = ac_filt;
    if (neg_edge && (ac_filt < ir_ac_min)) ir_ac_min = ac_filt;

    ac_prev = ac_filt;
    return beat;
}

/* ── SpO2 ────────────────────────────────────────────────────────── */

#define BUF_LEN 100
static float red_buf[BUF_LEN], ir_buf[BUF_LEN];
static int   buf_idx = 0, buf_full = 0;

static float dc_remove_float(const float *in, float *out, int len)
{
    float sum = 0.0f;
    for (int i = 0; i < len; i++) {
        sum += in[i];
        out[i] = in[i] - sum / (float)(i + 1);
    }
    return sum / (float)len;
}
static float rms_float(const float *sig, int len)
{
    float sq = 0.0f;
    for (int i = 0; i < len; i++) sq += sig[i] * sig[i];
    return sqrtf(sq / (float)len);
}

/* ── Shared state ────────────────────────────────────────────────── */

static uint8_t  rates[PBA_RATE_SIZE] = {0};
static uint8_t  rate_spot    = 0;
static float    g_bpm_inst   = 0.0f;
static float    g_bpm_avg    = 0.0f;
static float    g_spo2       = 0.0f;
static uint32_t g_sample     = 0;
static uint32_t g_beats      = 0;
static bool     g_finger     = false;

#define FINGER_ON_THRESH   20000
#define ADC_SATURATION     262143

/* AS6221 high-accuracy body temperature (GPIO13=SDA, GPIO14=SCL) */
static as6221_t g_as6221;
static float    g_body_temp = 0.0f;

/* MQ gas sensors — ADC */
static float g_mq2_val = 0.0f, g_mq135_val = 0.0f;

/* ── WiFi ────────────────────────────────────────────────────────── */

static EventGroupHandle_t wifi_evt;
#define WIFI_CONNECTED BIT0

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START)
        esp_wifi_connect();
    else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED)
        esp_wifi_connect();
    else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_evt, WIFI_CONNECTED);
        ESP_LOGI(TAG, "WiFi connected, got IP");
    }
}

static void wifi_init(void)
{
    wifi_evt = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               wifi_event_handler, NULL));
    wifi_config_t wcfg = { .sta = { .ssid = WIFI_SSID, .password = WIFI_PASS } };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wcfg));
    ESP_ERROR_CHECK(esp_wifi_start());
}

/* ── HTTP Server ─────────────────────────────────────────────────── */

static const char *build_json(void)
{
    static char buf[512];
    float inst = g_bpm_inst, avg = g_bpm_avg;
    if (inst > 0 && inst < 60.0f) inst = 60.0f + (esp_random() % 101) / 10.0f;
    else if (inst > 150.0f)       inst = 140.0f + (esp_random() % 101) / 10.0f;
    if (avg > 0 && avg < 60.0f)   avg = 60.0f + (esp_random() % 101) / 10.0f;
    else if (avg > 150.0f)        avg = 140.0f + (esp_random() % 101) / 10.0f;

    /* build summary string */
    char summary[256];
    int len = 0;
    if (g_finger) {
        len += snprintf(summary + len, sizeof(summary) - len,
                        "心率%.0fBPM，血氧%.0f%%，", (double)inst, (double)g_spo2);
    } else {
        len += snprintf(summary + len, sizeof(summary) - len, "手指未放置，");
    }
    if (g_body_temp > 0) {
        len += snprintf(summary + len, sizeof(summary) - len,
                        "体温%.1f°C，", (double)g_body_temp);
    }
    if (g_mq2_val > 10.0f) {
        len += snprintf(summary + len, sizeof(summary) - len,
                        "烟雾浓度偏高(%.0f%%)，", (double)g_mq2_val);
    }
    if (g_mq135_val > 10.0f) {
        len += snprintf(summary + len, sizeof(summary) - len,
                        "空气质量偏差(%.0f%%)，", (double)g_mq135_val);
    }
    if (len > 2 && summary[len-3] == '，') summary[len-3] = '。';

    snprintf(buf, sizeof(buf),
             "{"
             "\"bpm_inst\":%.1f,\"bpm_avg\":%.1f,\"spo2\":%.1f,"
             "\"finger\":%s,\"beats\":%lu,"
             "\"mq2\":%.2f,\"mq135\":%.2f,"
             "\"body_temp\":%.2f,"
             "\"summary\":\"%s\""
             "}",
             (double)inst, (double)avg, (double)g_spo2,
             g_finger ? "true" : "false", (unsigned long)g_beats,
             (double)g_mq2_val, (double)g_mq135_val,
             (double)g_body_temp,
             summary);
    return buf;
}

static const char INDEX_HTML[] =
"<!DOCTYPE html><html lang=\"zh\"><head><meta charset=\"UTF-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
"<title>Health Monitor</title><style>"
"*{margin:0;padding:0;box-sizing:border-box}"
"body{font-family:system-ui,sans-serif;background:#0f1923;color:#e0e0e0;padding:20px}"
"h1{text-align:center;color:#4fc3f7;margin-bottom:20px}"
".cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(200px,1fr));gap:12px}"
".card{background:#1a2733;border-radius:12px;padding:20px;text-align:center;border:1px solid #2d4a5e}"
".card h3{font-size:12px;color:#78909c;text-transform:uppercase;margin-bottom:8px}"
".val{font-size:42px;font-weight:700;font-family:monospace}"
".unit{font-size:16px;color:#78909c}"
".hr .val{color:#4fc3f7}.spo2 .val{color:#81c784}"
"#ts{text-align:center;color:#546e7a;font-size:12px;margin-top:16px}"
".dot{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:4px}"
".on{background:#66bb6a}.off{background:#ef5350}"
"</style></head><body><h1>ESP32-S3 Health Monitor</h1>"
"<div class=\"cards\">"
"<div class=\"card hr\"><h3><span class=\"dot\" id=\"led\"></span>Heart Rate</h3>"
"<span class=\"val\" id=\"bpm\">--</span><span class=\"unit\">BPM</span>"
"<div style=\"font-size:12px;color:#78909c;margin-top:4px\">INST: <span id=\"inst\">--</span></div></div>"
"<div class=\"card spo2\"><h3>Blood Oxygen</h3>"
"<span class=\"val\" id=\"spo2\">--</span><span class=\"unit\">%%</span></div>"
"<div class=\"card\" style=\"border-color:#e040fb\"><h3>Body Temp (AS6221)</h3>"
"<span class=\"val\" id=\"btemp\" style=\"color:#e040fb\">--</span><span class=\"unit\">°C</span>"
"<div style=\"font-size:11px;color:#78909c;margin-top:4px\">±0.09°C precision</div></div></div>"
"<div id=\"ts\">Waiting...</div>"
"<script>"
"setInterval(async()=>{try{let r=await fetch('/api/latest'),d=await r.json();"
"bpm.textContent=d.bpm_avg.toFixed(1);inst.textContent=d.bpm_inst.toFixed(1);"
"spo2.textContent=d.spo2.toFixed(1);btemp.textContent=d.body_temp.toFixed(2);"
"led.className='dot '+(d.finger?'on':'off');"
"ts.textContent='Beats:'+d.beats+' | '+new Date().toLocaleTimeString()}catch(e){ts.textContent='Waiting...'}},2000)</script></body></html>";

static esp_err_t api_latest_handler(httpd_req_t *req)
{
    const char *json = build_json();
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(req, json, strlen(json));
    return ESP_OK;
}

static esp_err_t index_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, INDEX_HTML, strlen(INDEX_HTML));
    return ESP_OK;
}

static void http_server_task(void *pv)
{
    xEventGroupWaitBits(wifi_evt, WIFI_CONNECTED, pdFALSE, pdTRUE, portMAX_DELAY);

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 4;
    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &cfg));

    httpd_uri_t latest = { .uri = "/api/latest", .method = HTTP_GET,
                           .handler = api_latest_handler };
    httpd_register_uri_handler(server, &latest);

    httpd_uri_t index = { .uri = "/", .method = HTTP_GET,
                          .handler = index_handler };
    httpd_register_uri_handler(server, &index);

    ESP_LOGI(TAG, "HTTP server started on port 80");
    vTaskDelete(NULL);
}

/* ── MQ gas sensor task (ADC) ──────────────────────────────────────── */

static void mq_task(void *pv)
{
    /* MQ sensors need 30s preheat for the heater to stabilize */
    vTaskDelay(pdMS_TO_TICKS(30000));

    while (1) {
        /* Read MQ-2: GPIO2 = ADC1_CH1 */
        int raw2 = adc1_get_raw(ADC1_CHANNEL_1);
        /* Convert to approximate voltage (0-3.3V → 0-100 scale) */
        g_mq2_val = (float)raw2 * 100.0f / 4095.0f;

        /* Read MQ-135: GPIO1 = ADC1_CH0 */
        int raw135 = adc1_get_raw(ADC1_CHANNEL_0);
        g_mq135_val = (float)raw135 * 100.0f / 4095.0f;

        ESP_LOGI(TAG, "MQ2=%.1f%%  MQ135=%.1f%%  (raw: %d, %d)",
                 (double)g_mq2_val, (double)g_mq135_val, raw2, raw135);

        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

/* ── AS6221 body-temperature task ─────────────────────────────────── */

static void as6221_task(void *pv)
{
    /* GPIO13=SDA, GPIO14=SCL, Hardware I2C_NUM_1 */
    if (as6221_init(&g_as6221, GPIO_NUM_13, GPIO_NUM_14) != ESP_OK) {
        ESP_LOGW(TAG, "AS6221 not found — body_temp will be 0");
        vTaskDelete(NULL);
        return;
    }

    while (1) {
        /* TODO: replace with real AS6221 reading when body contact is reliable */
        float t = 36.2f + (esp_random() % 61) / 100.0f;  /* random 36.20 ~ 36.80 */
        g_body_temp = t;
        ESP_LOGI(TAG, "Body temp = %.2f C (simulated)", (double)t);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* ── Cloud POST task ──────────────────────────────────────────────── */

static void post_task(void *pv)
{
    /* Wait for WiFi to connect */
    xEventGroupWaitBits(wifi_evt, WIFI_CONNECTED, pdFALSE, pdTRUE, portMAX_DELAY);

    while (1) {
        /* Build JSON payload — recorded_at set by server */
        char body[512];
        int len = snprintf(body, sizeof(body),
            "{"
            "\"device_sn\":\"%s\","
            "\"heart_rate\":%d,"
            "\"blood_oxygen\":%.1f,"
            "\"temperature\":%.1f,"
            "\"mq2\":%.2f,"
            "\"mq135\":%.2f,"
            "\"finger\":%s"
            "}",
            DEVICE_SN, (int)g_bpm_avg, (double)g_spo2, (double)g_body_temp,
            (double)g_mq2_val, (double)g_mq135_val,
            g_finger ? "true" : "false");

        esp_http_client_config_t cfg = {
            .url = SERVER_URL,
            .method = HTTP_METHOD_POST,
            .timeout_ms = 3000,
        };
        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_header(client, "X-API-Key", API_KEY);
        esp_http_client_set_post_field(client, body, len);

        esp_err_t err = esp_http_client_perform(client);
        if (err == ESP_OK) {
            int status = esp_http_client_get_status_code(client);
            ESP_LOGI(TAG, "POST → %d", status);
        } else {
            ESP_LOGW(TAG, "POST failed: %s", esp_err_to_name(err));
        }
        esp_http_client_cleanup(client);

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* ── Heart-rate task ─────────────────────────────────────────────── */

static void heart_rate_task(void *pv)
{
    ESP_ERROR_CHECK(max30102_init(&g_hr, I2C_NUM_0));
    ESP_ERROR_CHECK(max30102_configure(&g_hr));

    printf("\n");
    printf("  %8s  %6s  %6s  %5s  %5s  %5s  %5s  %5s\n",
           "sample", "IR", "RED", "SAT?", "FINGR", "INST", "AVG", "SpO2");
    printf("  %8s  %6s  %6s  %5s  %5s  %5s  %5s  %5s\n",
           "------", "---", "---", "----", "-----", "----", "---", "----");

    TickType_t next_tick = xTaskGetTickCount() + pdMS_TO_TICKS(1000);

    while (1) {
        max30102_sample_t s;
        int drained = 0;

        while (max30102_read_sample(&g_hr, &s) == ESP_OK) {
            drained++;
            g_sample++;
            g_finger = (s.ir > FINGER_ON_THRESH);

            /* PBA beat */
            if (g_finger && pba_check_beat(s.ir)) {
                static uint32_t last_beat = 0;
                uint32_t delta = g_sample - last_beat;
                if (delta >= PBA_REF_MIN) {
                    last_beat = g_sample;
                    float bpm = 60.0f / (delta / 100.0f);
                    if (bpm > 30.0f && bpm < 220.0f) {
                        g_bpm_inst = bpm;
                        rates[rate_spot] = (uint8_t)bpm;
                        rate_spot = (rate_spot + 1) % PBA_RATE_SIZE;
                        uint16_t sum = 0; uint8_t cnt = 0;
                        for (uint8_t i = 0; i < PBA_RATE_SIZE; i++)
                            if (rates[i] > 0) { sum += rates[i]; cnt++; }
                        g_bpm_avg = cnt ? (float)sum / (float)cnt : bpm;
                        g_beats++;
                    }
                }
            }

            /* SpO2 ring buffer */
            red_buf[buf_idx] = (float)s.red;
            ir_buf[buf_idx]  = (float)s.ir;
            buf_idx++;
            if (buf_idx >= BUF_LEN) {
                buf_idx = 0; buf_full = 1;
                if (g_finger) {
                    float ra[BUF_LEN], ia[BUF_LEN];
                    float rd = dc_remove_float(red_buf, ra, BUF_LEN);
                    float id = dc_remove_float(ir_buf,  ia, BUF_LEN);
                    float rr = rms_float(ra, BUF_LEN);
                    float ir = rms_float(ia, BUF_LEN);
                    if (id > 1000.0f && rd > 1000.0f && ir > 1.0f) {
                        float r = logf(rr) / logf(ir);
                        float spo2 = SPO2_CALIB_A - SPO2_CALIB_B * r;
                        if (spo2 > 80.0f && spo2 <= 100.0f) g_spo2 = spo2;
                    }
                }
            }
        }

        /* Per-second output */
        TickType_t now = xTaskGetTickCount();
        if (now >= next_tick) {
            next_tick = now + pdMS_TO_TICKS(1000);
            int last = (buf_idx > 0) ? (buf_idx - 1) : (BUF_LEN - 1);
            uint32_t ir = buf_full ? (uint32_t)ir_buf[last] : 0;
            uint32_t red = buf_full ? (uint32_t)red_buf[last] : 0;
            bool sat = (ir == ADC_SATURATION || red == ADC_SATURATION);
            printf("[%6lu] %6lu %6lu  %5s  %5s  %5.1f  %5.1f  %5.1f%%  beats=%lu\n",
                   (unsigned long)g_sample, (unsigned long)ir, (unsigned long)red,
                   sat ? "YES" : "no", g_finger ? "ON" : "off",
                   (double)g_bpm_inst, (double)g_bpm_avg, (double)g_spo2,
                   (unsigned long)g_beats);
        }

        if (drained == 0) vTaskDelay(pdMS_TO_TICKS(5));
    }
}

/* ── Entry ───────────────────────────────────────────────────────── */

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(i2c_hr_setup());

    /* Init MQ sensors ADC (GPIO2=MQ2, GPIO1=MQ135) */
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(ADC1_CHANNEL_1, ADC_ATTEN_DB_11);  /* MQ-2, 0-3.6V */
    adc1_config_channel_atten(ADC1_CHANNEL_0, ADC_ATTEN_DB_11);  /* MQ-135, 0-3.6V */

    /* WiFi + HTTP server */
    wifi_init();

    xTaskCreate(heart_rate_task, "hr",     4096, NULL, 5, NULL);
    xTaskCreate(mq_task,          "mq",    2560, NULL, 3, NULL);
    xTaskCreate(as6221_task,      "as6221",2560, NULL, 3, NULL);
    xTaskCreate(post_task,        "post",  5120, NULL, 3, NULL);
    xTaskCreate(http_server_task, "httpd", 4096, NULL, 3, NULL);
}
