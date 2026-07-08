#include "app_provisioning.h"
#include "app_mywifi.h"

#include <string.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_http_server.h"

static const char *TAG = "provisioning";

#define PROV_NVS_NAMESPACE "wifi_prov"
#define PROV_NVS_KEY_SSID  "sta_ssid"
#define PROV_NVS_KEY_PASS  "sta_pass"
#define PROV_NVS_KEY_VER   "prov_ver"

/* ─── NVS credential storage ─────────────────────────────── */

esp_err_t app_provisioning_load_creds(char *ssid_out, char *pass_out)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(PROV_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No saved WiFi credentials (nvs_open failed)");
        return err;
    }

    size_t len = 33;
    err = nvs_get_str(handle, PROV_NVS_KEY_SSID, ssid_out, &len);
    if (err != ESP_OK) {
        nvs_close(handle);
        return err;
    }

    len = 65;
    err = nvs_get_str(handle, PROV_NVS_KEY_PASS, pass_out, &len);
    nvs_close(handle);
    return err;
}

esp_err_t app_provisioning_save_creds(const char *ssid, const char *pass)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(PROV_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;

    nvs_set_str(handle, PROV_NVS_KEY_SSID, ssid);
    nvs_set_str(handle, PROV_NVS_KEY_PASS, pass);
    nvs_set_u8(handle, PROV_NVS_KEY_VER, 1);
    nvs_commit(handle);
    nvs_close(handle);

    ESP_LOGI(TAG, "WiFi credentials saved: SSID=%s", ssid);
    return ESP_OK;
}

/* ─── DNS Captive Portal ─────────────────────────────────── */

static void dns_server_task(void *pvParameters)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "DNS: socket create failed");
        vTaskDelete(NULL);
        return;
    }

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port   = htons(53),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "DNS: bind failed");
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "DNS captive portal started on port 53");

    uint8_t rx_buf[512];
    uint8_t tx_buf[512];
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    while (1) {
        int len = recvfrom(sock, rx_buf, sizeof(rx_buf), 0,
                           (struct sockaddr *)&client, &client_len);
        if (len < 12) continue; // DNS header minimum

        // Build minimal DNS response: copy query header, set response flags
        memset(tx_buf, 0, sizeof(tx_buf));
        memcpy(tx_buf, rx_buf, 2);            // Transaction ID
        tx_buf[2] = 0x81; tx_buf[3] = 0x80;    // Flags: standard response, no error
        tx_buf[4] = rx_buf[4]; tx_buf[5] = rx_buf[5]; // QDCOUNT (copy)
        tx_buf[6] = 0x00; tx_buf[7] = 0x01;    // ANCOUNT = 1
        // NSCOUNT=0, ARCOUNT=0 already from memset

        // Copy original question section
        int qd_end = 12;
        while (qd_end < len && rx_buf[qd_end] != 0) qd_end++; // skip QNAME
        qd_end += 5; // null byte + QTYPE(2) + QCLASS(2)
        if (qd_end > len) qd_end = len;
        memcpy(tx_buf + 12, rx_buf + 12, qd_end - 12);

        // Answer section: name pointer, type=A, class=IN, TTL=300, RDATA=192.168.4.1
        int offset = qd_end;
        tx_buf[offset++] = 0xC0; tx_buf[offset++] = 0x0C; // name pointer to question
        tx_buf[offset++] = 0x00; tx_buf[offset++] = 0x01; // TYPE = A
        tx_buf[offset++] = 0x00; tx_buf[offset++] = 0x01; // CLASS = IN
        tx_buf[offset++] = 0x00; tx_buf[offset++] = 0x00;
        tx_buf[offset++] = 0x01; tx_buf[offset++] = 0x2C; // TTL = 300
        tx_buf[offset++] = 0x00; tx_buf[offset++] = 0x04; // RDLENGTH = 4
        tx_buf[offset++] = 192;                             // 192.168.4.1
        tx_buf[offset++] = 168;
        tx_buf[offset++] = 4;
        tx_buf[offset++] = 1;

        sendto(sock, tx_buf, offset, 0, (struct sockaddr *)&client, client_len);
    }
}

/* ─── HTTP handlers ──────────────────────────────────────── */

static const char *PROV_HTML_PAGE =
"<!DOCTYPE html><html lang=\"zh-CN\"><head>"
"<meta charset=\"UTF-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1.0\">"
"<title>Yahboom WiFi 配置</title>"
"<style>"
"*{margin:0;padding:0;box-sizing:border-box}"
"body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;"
"background:linear-gradient(135deg,#667eea,#764ba2);min-height:100vh;"
"display:flex;align-items:center;justify-content:center;padding:20px}"
".card{background:#fff;border-radius:16px;padding:30px 24px;max-width:420px;"
"width:100%;box-shadow:0 20px 60px rgba(0,0,0,.3)}"
"h2{text-align:center;color:#333;margin-bottom:8px;font-size:22px}"
".sub{text-align:center;color:#999;font-size:13px;margin-bottom:16px}"
".warn{background:#fff3cd;border:1px solid #ffc107;border-radius:10px;padding:10px 14px;"
"font-size:12px;color:#856404;margin-bottom:16px;text-align:center;line-height:1.6}"
".label{font-size:14px;color:#555;margin-bottom:6px;display:block}"
"input[type=password],input[type=text]{width:100%;padding:12px;"
"border:2px solid #e0e0e0;border-radius:10px;font-size:15px;outline:none;"
"transition:border-color .2s;margin-bottom:16px}"
"input:focus{border-color:#667eea}"
".btn{width:100%;padding:14px;border:none;border-radius:10px;"
"background:linear-gradient(135deg,#667eea,#764ba2);color:#fff;font-size:16px;"
"font-weight:600;cursor:pointer;transition:opacity .2s;margin-bottom:8px}"
".btn:disabled{opacity:.6;cursor:not-allowed}"
".btn-refresh{width:100%;padding:10px;margin-bottom:16px;border:2px solid #667eea;"
"border-radius:10px;background:#fff;color:#667eea;font-size:14px;cursor:pointer}"
".status{margin-top:16px;padding:12px;border-radius:10px;text-align:center;"
"font-size:14px;display:none}"
".status.info{background:#e3f2fd;color:#1565c0;display:block}"
".status.ok{background:#e8f5e9;color:#2e7d32;display:block}"
".status.err{background:#ffebee;color:#c62828;display:block}"
".ap-item{display:flex;align-items:center;padding:8px 12px;border:2px solid #e0e0e0;"
"border-radius:10px;margin-bottom:8px;cursor:pointer;transition:border-color .2s}"
".ap-item:hover{border-color:#667eea}"
".ap-item .sig{width:28px;height:28px;margin-right:10px}"
".ap-item .name{flex:1;font-size:14px;color:#333;overflow:hidden;"
"text-overflow:ellipsis;white-space:nowrap}"
".ap-item .lock{font-size:12px;color:#999;margin-left:8px}"
".ap-list{max-height:220px;overflow-y:auto;margin-bottom:16px}"
"</style></head><body>"
"<div class=\"card\">"
"<h2>Yahboom WiFi 配置</h2>"
"<p class=\"sub\">请保持连接此 WiFi 热点</p>"
"<div class=\"warn\">&#9888; <b>重要提示</b><br>请关闭手机<b>移动数据</b>后再操作！<br>如页面加载失败，请关闭移动数据后刷新重试。<br>请勿在配置过程中离开此页面或切回移动数据。</div>"
"<button class=\"btn-refresh\" onclick=\"scanWifi()\">&#x21bb; 扫描附近 WiFi</button>"
"<div class=\"ap-list\" id=\"aplist\"></div>"
"<label class=\"label\">WiFi 名称 (SSID)</label>"
"<input type=\"text\" id=\"ssid\" placeholder=\"选择或输入 WiFi 名称\" autocomplete=\"off\">"
"<label class=\"label\">WiFi 密码</label>"
"<input type=\"password\" id=\"pwd\" placeholder=\"请输入 WiFi 密码\">"
"<button class=\"btn\" id=\"connectBtn\" onclick=\"connectWifi()\">连接</button>"
"<div class=\"status\" id=\"status\"></div>"
"</div><script>"
"function setStatus(msg,type){var s=document.getElementById('status');"
"s.textContent=msg;s.className='status '+type;console.log(msg)}"
"function scanWifi(){"
"setStatus('正在扫描 WiFi...','info');"
"var btn=document.getElementById('connectBtn');btn.disabled=true;"
"fetch('/api/scan').then(function(r){if(!r.ok)throw Error('HTTP '+r.status);return r.json()}).then(function(list){"
"var h='';list.forEach(function(ap){"
"h+='<div class=\"ap-item\" onclick=\"document.getElementById(\\'ssid\\').value=this.querySelector(\\'.name\\').textContent\" style=\"cursor:pointer\">';"
"h+='<svg class=\"sig\" viewBox=\"0 0 24 24\" width=\"24\" height=\"24\"><path d=\"M12 3C7.03 3 3 7.03 3 12h2a7 7 0 0114 0h2c0-4.97-4.03-9-9-9z\" fill=\"#667eea\"/><path d=\"M12 7c-2.76 0-5 2.24-5 5h2a3 3 0 016 0h2c0-2.76-2.24-5-5-5z\" fill=\"#667eea\"/><circle cx=\"12\" cy=\"16\" r=\"2\" fill=\"#667eea\"/></svg>';"
"h+='<span class=\"name\">'+ap.ssid+'</span>';"
"h+='<span class=\"lock\">'+(ap.auth>0?'锁':'开放')+' ('+ap.rssi+'dBm)</span>';"
"h+='</div>'});"
"document.getElementById('aplist').innerHTML=h||'<p style=\"color:#999;text-align:center\">未发现 WiFi — 请重试扫描</p>';"
"setStatus('扫描完成，共 '+list.length+' 个 WiFi','info');"
"btn.disabled=false;"
"}).catch(function(e){"
"setStatus('扫描失败: '+e.message+'，请重试','err');"
"btn.disabled=false;"
"})}"
"function connectWifi(){"
"var ssid=document.getElementById('ssid').value.trim();"
"if(!ssid){setStatus('请选择或输入 WiFi 名称','err');return}"
"var pwd=document.getElementById('pwd').value;"
"var btn=document.getElementById('connectBtn');"
"setStatus('正在连接 '+ssid+' ...','info');"
"btn.disabled=true;btn.textContent='连接中...';"
"fetch('/api/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},"
"body:'ssid='+encodeURIComponent(ssid)+'&pwd='+encodeURIComponent(pwd)})"
".then(function(r){return r.json()}).then(function(res){"
"if(res.status==='ok'){setStatus('连接成功！设备即将重启...','ok');btn.textContent='已连接'}"
"else if(res.status==='saved'){setStatus('凭据已保存，正在重启...','info');btn.textContent='已保存'}"
"else{setStatus('连接失败: '+res.msg,'err');btn.disabled=false;btn.textContent='连接'}})"
".catch(function(e){setStatus('请求失败: '+e.message+'。请确认未切回移动数据','err');"
"btn.disabled=false;btn.textContent='连接'})}"
"scanWifi();"
"</script></body></html>";

static esp_err_t prov_index_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "HTTP GET / (index page)");
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, PROV_HTML_PAGE, strlen(PROV_HTML_PAGE));
}

static esp_err_t prov_scan_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "HTTP GET /api/scan");

    wifi_scan_config_t scan_cfg = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
    };

    esp_err_t err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "WiFi scan start failed: %s", esp_err_to_name(err));
        const char *resp = "[]";
        httpd_resp_set_type(req, "application/json; charset=utf-8");
        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        return httpd_resp_send(req, resp, strlen(resp));
    }

    uint16_t ap_count = 0;
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_count));
    ESP_LOGI(TAG, "WiFi scan found %d APs", ap_count);

    wifi_ap_record_t *ap_list = (wifi_ap_record_t *)malloc(ap_count * sizeof(wifi_ap_record_t));
    if (ap_list == NULL) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_list));

    // Build JSON
    char *json = (char *)malloc(ap_count * 160 + 64);
    if (json == NULL) {
        free(ap_list);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    char *p = json;
    *p++ = '[';
    for (int i = 0; i < ap_count; i++) {
        if (i > 0) *p++ = ',';
        // Escape special chars in SSID
        p += sprintf(p, "{\"ssid\":\"");
        for (int j = 0; ap_list[i].ssid[j] && j < 32; j++) {
            char c = ap_list[i].ssid[j];
            if (c == '"' || c == '\\') *p++ = '\\';
            *p++ = c;
        }
        p += sprintf(p, "\",\"rssi\":%d,\"auth\":%d}",
                     ap_list[i].rssi, ap_list[i].authmode);
    }
    *p++ = ']';
    *p = '\0';

    free(ap_list);

    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    esp_err_t ret = httpd_resp_send(req, json, strlen(json));
    free(json);
    return ret;
}

/* ─── URL decode helper ──────────────────────────────────── */

static void url_decode(char *dst, const char *src, size_t dst_size)
{
    char *out = dst;
    const char *in = src;
    while (*in && (out - dst) < (int)(dst_size - 1)) {
        if (*in == '%' && in[1] && in[2]) {
            char hex[3] = {in[1], in[2], '\0'};
            *out++ = (char)strtol(hex, NULL, 16);
            in += 3;
        } else if (*in == '+') {
            *out++ = ' ';
            in++;
        } else {
            *out++ = *in++;
        }
    }
    *out = '\0';
}

static esp_err_t prov_connect_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "HTTP POST /api/connect");

    char ssid[33] = {0};
    char pwd[65] = {0};

    // Read POST body
    char body[256] = {0};
    int recv_len = httpd_req_recv(req, body, sizeof(body) - 1);
    ESP_LOGI(TAG, "Received POST body (%d bytes): %s", recv_len, body);
    if (recv_len <= 0) {
        const char *resp = "{\"status\":\"err\",\"msg\":\"empty body\"}";
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_send(req, resp, strlen(resp));
    }

    // Parse application/x-www-form-urlencoded manually with URL decode
    char *ssid_start = strstr(body, "ssid=");
    char *pwd_start = strstr(body, "&pwd=");
    if (ssid_start) {
        ssid_start += 5; // skip "ssid="
        size_t ssid_len = pwd_start ? (size_t)(pwd_start - ssid_start) : strlen(ssid_start);
        char raw_ssid[100] = {0};
        if (ssid_len < sizeof(raw_ssid)) {
            memcpy(raw_ssid, ssid_start, ssid_len);
            url_decode(ssid, raw_ssid, sizeof(ssid));
        }
    }
    if (pwd_start) {
        pwd_start += 5; // skip "&pwd="
        char raw_pwd[100] = {0};
        strncpy(raw_pwd, pwd_start, sizeof(raw_pwd) - 1);
        url_decode(pwd, raw_pwd, sizeof(pwd));
    }

    ESP_LOGI(TAG, "Parsed: SSID=%s, PWD len=%d", ssid, (int)strlen(pwd));

    if (ssid[0] == '\0') {
        const char *resp = "{\"status\":\"err\",\"msg\":\"SSID is required\"}";
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_send(req, resp, strlen(resp));
    }

    // Send response BEFORE any WiFi operation so the client receives it
    const char *resp = "{\"status\":\"ok\",\"msg\":\"connecting, will reboot\"}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    esp_err_t ret = httpd_resp_send(req, resp, strlen(resp));

    // Wait for the response to flush to the client
    vTaskDelay(pdMS_TO_TICKS(500));

    // WiFi is already in APSTA mode — just configure STA and connect
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, pwd, sizeof(wifi_config.sta.password) - 1);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config);

    ESP_LOGI(TAG, "Connecting STA to %s...", ssid);
    esp_err_t connect_err = esp_wifi_connect();
    if (connect_err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_connect failed: %s", esp_err_to_name(connect_err));
    }

    // Save credentials regardless
    app_provisioning_save_creds(ssid, pwd);

    // Reboot after a delay to allow the connection attempt to proceed
    // On next boot, the saved credentials will be used
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();

    return ret;
}

/* ─── 404 catch-all → redirect to index ──────────────────── */

static esp_err_t prov_404_handler(httpd_req_t *req, httpd_err_code_t err)
{
    ESP_LOGI(TAG, "404 redirect: %s → /", req->uri);
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_set_type(req, "text/html");
    const char *msg = "<html><head><meta http-equiv=\"refresh\" content=\"0;url=/\"/></head><body>Redirecting...</body></html>";
    return httpd_resp_send(req, msg, strlen(msg));
}

/* ─── Captive portal OS detection endpoints ───────────────── */

// iOS/macOS: http://captive.apple.com/hotspot-detect.html
static esp_err_t prov_apple_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Apple captive portal check → redirect");
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

// Android: http://connectivitycheck.gstatic.com/generate_204
static esp_err_t prov_google_204_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Google captive portal check → 204");
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, NULL, 0);
}

// Generic: /generate_204, /ncsi.txt, /hotspot-detect.html, /connecttest.txt
static esp_err_t prov_generic_check_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Captive portal check: %s → 204", req->uri);
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, NULL, 0);
}

/* ─── Provisioning entry point ───────────────────────────── */

void app_provisioning_run(void)
{
    ESP_LOGI(TAG, "Entering SoftAP provisioning mode...");

    // Build unique AP SSID: Yahboom_Config_XXXX (last 4 hex digits of MAC)
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char ap_ssid[32];
    snprintf(ap_ssid, sizeof(ap_ssid), "Yahboom_Config_%02X%02X",
             mac[4], mac[5]);

    // Start SoftAP
    app_mywifi_init_softap(ap_ssid, NULL);

    // Start DNS captive portal
    xTaskCreate(dns_server_task, "dns_server", 3 * 1024, NULL, 5, NULL);

    // Start HTTP provisioning server on port 80
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = 16;

    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start provisioning HTTP server");
        return;
    }

    // Main page
    httpd_uri_t index_uri = {
        .uri = "/", .method = HTTP_GET,
        .handler = prov_index_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &index_uri);

    // API endpoints
    httpd_uri_t scan_uri = {
        .uri = "/api/scan", .method = HTTP_GET,
        .handler = prov_scan_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &scan_uri);

    httpd_uri_t connect_uri = {
        .uri = "/api/connect", .method = HTTP_POST,
        .handler = prov_connect_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &connect_uri);

    // Captive portal detection endpoints
    httpd_uri_t apple_uri = {
        .uri = "/hotspot-detect.html", .method = HTTP_GET,
        .handler = prov_apple_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &apple_uri);

    httpd_uri_t google_uri = {
        .uri = "/generate_204", .method = HTTP_GET,
        .handler = prov_google_204_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &google_uri);

    httpd_uri_t ncsi_uri = {
        .uri = "/ncsi.txt", .method = HTTP_GET,
        .handler = prov_generic_check_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &ncsi_uri);

    httpd_uri_t mstest_uri = {
        .uri = "/connecttest.txt", .method = HTTP_GET,
        .handler = prov_generic_check_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &mstest_uri);

    httpd_uri_t redirect_uri = {
        .uri = "/redirect", .method = HTTP_GET,
        .handler = prov_generic_check_handler, .user_ctx = NULL};
    httpd_register_uri_handler(server, &redirect_uri);

    // 404 catch-all: any unknown path → redirect to /
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, prov_404_handler);

    ESP_LOGI(TAG, "Provisioning AP: SSID=%s, connect to 192.168.4.1", ap_ssid);
    ESP_LOGI(TAG, "Captive portal enabled — auto-redirect on connect");
    ESP_LOGI(TAG, "Waiting for user to configure WiFi...");

    // Block indefinitely — prov_connect_handler will call esp_restart()
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
