/*
 * BMP180 Driver — Software I2C, 25 kbps, GPIO12/13
 *
 * I2C primitives cloned from working mems_gas driver.
 * Calibration read per-coefficient with 15ms settle time.
 */

#include "bmp180.h"
#include <math.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "bmp180";

static uint8_t g_addr = 0x77;

#define REG_CTRL  0xF4
#define REG_DATA  0xF6
#define CMD_TEMP  0x2E
#define CMD_PRESS 0x34

/* ── I2C primitives (identical to working mems_gas) ──────────── */

static void sda_out(bmp180_t *s)
{ gpio_set_direction(s->sda, GPIO_MODE_OUTPUT_OD); gpio_set_level(s->sda, 1); }
static void sda_in(bmp180_t *s)
{ gpio_set_direction(s->sda, GPIO_MODE_INPUT); }

static void dly(void) { esp_rom_delay_us(20); }  /* 25 kbps */

static void start(bmp180_t *s)
{
    sda_out(s); gpio_set_level(s->sda, 1); gpio_set_level(s->scl, 1);
    dly(); gpio_set_level(s->sda, 0); dly(); gpio_set_level(s->scl, 0);
}
static void stop(bmp180_t *s)
{
    sda_out(s); gpio_set_level(s->sda, 0); gpio_set_level(s->scl, 1);
    dly(); gpio_set_level(s->sda, 1); dly();
}

static int write_byte(bmp180_t *s, uint8_t b)
{
    sda_out(s);
    for (int i = 7; i >= 0; i--) {
        gpio_set_level(s->sda, (b >> i) & 1);
        esp_rom_delay_us(4); gpio_set_level(s->scl, 1);
        dly(); gpio_set_level(s->scl, 0);
    }
    sda_in(s); esp_rom_delay_us(4); gpio_set_level(s->scl, 1);
    dly(); int ack = gpio_get_level(s->sda);
    esp_rom_delay_us(4); gpio_set_level(s->scl, 0);
    return ack;
}

static uint8_t read_byte(bmp180_t *s, int ack)
{
    sda_in(s); uint8_t b = 0;
    for (int i = 7; i >= 0; i--) {
        gpio_set_level(s->scl, 1); dly();
        if (gpio_get_level(s->sda)) b |= (1 << i);
        gpio_set_level(s->scl, 0); esp_rom_delay_us(4);
    }
    sda_out(s); gpio_set_level(s->sda, ack ? 0 : 1);
    esp_rom_delay_us(4); gpio_set_level(s->scl, 1);
    dly(); gpio_set_level(s->scl, 0); esp_rom_delay_us(4);
    return b;
}

/* ── Register access ──────────────────────────────────────────── */

static int read_16(bmp180_t *s, uint8_t reg, int16_t *val)
{
    uint8_t aw = (uint8_t)(g_addr << 1);
    uint8_t ar = aw | 1;
    uint8_t hi, lo;

    /* Write register address */
    start(s);
    if (write_byte(s, aw)) { stop(s); return -1; }
    if (write_byte(s, reg)) { stop(s); return -1; }
    stop(s);
    vTaskDelay(pdMS_TO_TICKS(1));  /* settle */

    /* Read 2 bytes */
    start(s);
    if (write_byte(s, ar)) { stop(s); return -1; }
    hi = read_byte(s, 1);   /* ACK */
    lo = read_byte(s, 0);   /* NACK */
    stop(s);

    *val = ((int16_t)hi << 8) | lo;
    return 0;
}

/* ── Probe ───────────────────────────────────────────────────── */

static bool probe(bmp180_t *s, uint8_t addr)
{
    g_addr = addr;
    int16_t dummy;
    if (read_16(s, 0xD0, &dummy) == 0) {
        ESP_LOGI(TAG, "chip ID raw=0x%04X @ 0x%02X", (unsigned)dummy, addr);
        return true;
    }
    return false;
}

/* ── Calibration — per-coefficient reads ─────────────────────── */

static esp_err_t read_cal(bmp180_t *s)
{
    int16_t v;
    #define RD(reg, dst) do { \
        if (read_16(s, (reg), &v) != 0) { ESP_LOGE(TAG, "cal fail @ 0x%02X", (reg)); return ESP_FAIL; } \
        (dst) = v; \
    } while(0)

    RD(0xAA, s->ac1); RD(0xAC, s->ac2); RD(0xAE, s->ac3);
    RD(0xB0, s->ac4); RD(0xB2, s->ac5); RD(0xB4, s->ac6);
    RD(0xB6, s->b1);  RD(0xB8, s->b2);  RD(0xBA, s->mb);
    RD(0xBC, s->mc);  RD(0xBE, s->md);
    #undef RD

    ESP_LOGI(TAG, "AC1=%d AC2=%d AC3=%d AC4=%u AC5=%u AC6=%u",
             s->ac1, s->ac2, s->ac3, (unsigned)s->ac4, (unsigned)s->ac5, (unsigned)s->ac6);
    return ESP_OK;
}

/* ── Read raw ────────────────────────────────────────────────── */

static int read_ut(bmp180_t *s, int32_t *ut)
{
    uint8_t aw = (uint8_t)(g_addr << 1);

    start(s);
    if (write_byte(s, aw)) { stop(s); return -1; }
    if (write_byte(s, REG_CTRL)) { stop(s); return -1; }
    if (write_byte(s, CMD_TEMP)) { stop(s); return -1; }
    stop(s);
    vTaskDelay(pdMS_TO_TICKS(10));

    uint8_t buf[2];
    uint8_t ar = aw | 1;
    start(s);
    if (write_byte(s, ar)) { stop(s); return -1; }
    buf[0] = read_byte(s, 1);
    buf[1] = read_byte(s, 0);
    stop(s);

    *ut = ((int32_t)buf[0] << 8) | buf[1];
    return 0;
}

static int read_up(bmp180_t *s, int32_t *up)
{
    uint8_t aw = (uint8_t)(g_addr << 1);

    start(s);
    if (write_byte(s, aw)) { stop(s); return -1; }
    if (write_byte(s, REG_CTRL)) { stop(s); return -1; }
    if (write_byte(s, CMD_PRESS)) { stop(s); return -1; }
    stop(s);
    vTaskDelay(pdMS_TO_TICKS(10));

    uint8_t buf[3];
    uint8_t ar = aw | 1;
    start(s);
    if (write_byte(s, ar)) { stop(s); return -1; }
    buf[0] = read_byte(s, 1);
    buf[1] = read_byte(s, 1);
    buf[2] = read_byte(s, 0);
    stop(s);

    *up = (((int32_t)buf[0] << 16) | ((int32_t)buf[1] << 8) | buf[2]) >> 8;
    return 0;
}

/* ── Compensation ────────────────────────────────────────────── */

static int32_t comp_T(int32_t ut, const bmp180_t *s)
{
    if (s->ac5 == 0) return (int32_t)(ut * 0.1f);
    int32_t x1 = ((ut - s->ac6) * s->ac5) >> 15;
    int32_t x2 = ((int32_t)s->mc << 11) / (x1 + s->md);
    return x1 + x2;
}

static int32_t comp_P(int32_t up, int32_t b5, const bmp180_t *s)
{
    if (s->ac1 == 0) return up;
    int32_t b6 = b5 - 4000;
    int32_t x1 = ((int32_t)s->b2 * ((b6 * b6) >> 12)) >> 11;
    int32_t x2 = ((int32_t)s->ac2 * b6) >> 11;
    int32_t x3 = x1 + x2;
    int32_t b3 = ((((int32_t)s->ac1 * 4 + x3)) + 2) >> 2;
    x1 = ((int32_t)s->ac3 * b6) >> 13;
    x2 = ((int32_t)s->b1 * ((b6 * b6) >> 12)) >> 16;
    x3 = (x1 + x2 + 2) >> 2;
    uint32_t b4 = ((uint32_t)s->ac4 * (uint32_t)(x3 + 32768)) >> 15;
    uint32_t b7 = ((uint32_t)up - b3) * 50000UL;
    int32_t p = (b7 < 0x80000000UL) ? (int32_t)((b7 * 2) / b4)
                                    : (int32_t)((b7 / b4) * 2);
    x1 = (p >> 8) * (p >> 8);
    x1 = (x1 * 3038) >> 16;
    x2 = (-7357 * p) >> 16;
    return p + ((x1 + x2 + 3791) >> 4);
}

/* ── Public ──────────────────────────────────────────────────── */

esp_err_t bmp180_init(bmp180_t *sensor, gpio_num_t sda, gpio_num_t scl)
{
    sensor->sda = sda; sensor->scl = scl;
    sensor->online = false;

    gpio_config_t io = {
        .pin_bit_mask = (1ULL << scl), .mode = GPIO_MODE_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE, .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    io.pin_bit_mask = (1ULL << sda);
    gpio_config(&io);
    gpio_set_level(scl, 1); gpio_set_level(sda, 1);

    if (!probe(sensor, 0x77) && !probe(sensor, 0x76)) {
        ESP_LOGW(TAG, "not found");
        return ESP_ERR_TIMEOUT;
    }

    if (read_cal(sensor) != ESP_OK) {
        ESP_LOGW(TAG, "calibration failed");
        return ESP_ERR_TIMEOUT;
    }

    sensor->online = true;
    ESP_LOGI(TAG, "ready");
    return ESP_OK;
}

esp_err_t bmp180_read(bmp180_t *sensor)
{
    if (!sensor->online) return ESP_ERR_INVALID_STATE;

    int32_t ut, up;
    if (read_ut(sensor, &ut) != 0) return ESP_ERR_TIMEOUT;
    if (read_up(sensor, &up) != 0) return ESP_ERR_TIMEOUT;

    int32_t b5 = comp_T(ut, sensor);
    sensor->temperature = (float)(b5 + 8) / 160.0f;
    sensor->pressure = (float)comp_P(up, b5, sensor);
    sensor->altitude = 44330.0f * (1.0f - powf(sensor->pressure / 101325.0f, 1.0f / 5.255f));
    return ESP_OK;
}
