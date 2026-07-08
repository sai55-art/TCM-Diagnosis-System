/*
 * WiFi 配网 — 复用摄像头 HTTP 服务器 (端口 80)
 * 挂载在 /wifi 路径
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "nvs.h"
#include "esp_http_server.h"

static const char *TAG = "wifi_cfg";

/* NVS */
#define NVS_NS "wifi_cfg"
extern char wifi_SSID[20];
extern char wifi_PASSWD[20];

bool wifi_config_is_set(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = 20; char buf[20] = {0};
    bool ok = (nvs_get_str(h, "ssid", buf, &len) == ESP_OK && buf[0]);
    nvs_close(h);
    return ok;
}

void wifi_config_load(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    size_t len = 20;
    nvs_get_str(h, "ssid", wifi_SSID, &len);
    len = 20;
    nvs_get_str(h, "pass", wifi_PASSWD, &len);
    nvs_close(h);
    ESP_LOGI(TAG, "NVS -> SSID:%s", wifi_SSID);
}

static void wifi_config_save(const char *ssid, const char *pass) {
    nvs_handle_t h;
    nvs_open(NVS_NS, NVS_READWRITE, &h);
    nvs_set_str(h, "ssid", ssid);
    nvs_set_str(h, "pass", pass ? pass : "");
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "Saved: %s", ssid);
}

/* WiFi 扫描 JSON */
static const char* scan_json(void) {
    static char buf[1536];
    wifi_ap_record_t aps[20];
    uint16_t n = 20;
    wifi_mode_t m; esp_wifi_get_mode(&m);
    if (!(m & WIFI_MODE_STA)) esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_scan_start(NULL, true);
    if (esp_wifi_scan_get_ap_records(&n, aps) != ESP_OK) n = 0;
    char *p = buf;
    p += snprintf(p, sizeof(buf)-(p-buf), "{\"a\":[");
    for (int i = 0; i < n; i++) {
        if (i) *p++ = ',';
        char esc[64]={0}; const char *s=(const char*)aps[i].ssid; char *d=esc;
        while (*s && (d-esc)<62){if(*s=='"'){*d++='\\';*d++='"';}else if(*s=='\\'){*d++='\\';*d++='\\';}else *d++=*s;s++;}
        p += snprintf(p, sizeof(buf)-(p-buf), "{\"s\":\"%s\",\"r\":%d}", esc, aps[i].rssi);
        if (p >= buf+sizeof(buf)) break;
    }
    snprintf(p, sizeof(buf)-(p-buf), "]}");
    return buf;
}

/* HTML 配网页面 */
static const char PAGE[] =
"<!DOCTYPE html><html lang=zh><head><meta charset=UTF-8>"
"<meta name=viewport content='width=device-width,initial-scale=1'>"
"<title>配网</title><style>*{margin:0;padding:0;box-sizing:border-box}"
"body{font-family:sans-serif;background:#111;color:#eee;padding:16px}"
"h2{color:#e94560;margin-bottom:12px;font-size:18px}"
".l{font-size:12px;color:#888;margin:8px 0 4px}"
"input,button{width:100%;padding:10px;border-radius:8px;border:1px solid #333;"
"background:#222;color:#eee;font-size:14px;margin:4px 0}"
"button{background:#e94560;border:none;font-weight:bold;cursor:pointer;margin-top:12px}"
"button:disabled{background:#555}"
".list{max-height:200px;overflow-y:auto;margin:4px 0}"
".ap{padding:10px;margin:3px 0;background:#222;border-radius:8px;cursor:pointer;"
"display:flex;border:2px solid #222}.ap:hover,.ap.sel{border-color:#e94560}"
".ap span{flex:1;font-size:13px}.ap b{color:#888;font-size:11px}"
".st{text-align:center;padding:10px;border-radius:8px;margin-top:8px;display:none}"
".st.i{display:block;background:#1a237e;color:#64b5f6}"
".st.o{display:block;background:#1b5e20;color:#81c784}"
"</style></head><body><h2>&#x1F4F7; WiFi 配网</h2>"
"<div class=l>WiFi 网络</div><div class=list id=ls>扫描中...</div>"
"<div class=l>密码</div><input id=pw type=password placeholder='WiFi 密码'>"
"<button id=go onclick=C()>连接</button>"
"<div class=st id=st></div><script>"
"var sel='';function $(id){return document.getElementById(id)}"
"function M(m,c){var s=$('st');s.textContent=m;s.className='st '+c}"
"async function S(){try{var r=await fetch('/wifi_scan');var d=await r.json();"
"var h='';if(!d.a||!d.a.length){h='未发现 WiFi'}else{"
"d.a.sort(function(a,b){return b.r-a.r});"
"for(var i=0;i<d.a.length;i++){var a=d.a[i];"
"h+='<div class=ap'+(a.s==sel?' sel':'')+' onclick=T(this,\\''+a.s+'\\')>"
"<span>'+a.s+'</span><b>'+(a.r>-60?'强':a.r>-75?'中':'弱')+'</b></div>'}}"
"$('ls').innerHTML=h}catch(e){$('ls').innerHTML='扫描失败'}}"
"function T(e,n){var is=document.querySelectorAll('.ap');"
"for(var i=0;i<is.length;i++)is[i].classList.remove('sel');"
"e.classList.add('sel');sel=n;$('pw').focus()}"
"var ing=false;async function C(){if(ing)return;"
"var w=sel||prompt('WiFi 名称:');if(!w){M('请选择WiFi','e');return}"
"var p=$('pw').value;ing=true;$('go').disabled=true;$('go').textContent='连接中...';"
"M('正在连接 '+w+'...','i');"
"try{await fetch('/wifi_save',{method:'POST',body:w+'\\n'+p});"
"M('已保存! 正在重启...','o');}catch(e){M('已保存! 重启中...','o')}}"
"S()</script></body></html>";

/* HTTP handlers */
static esp_err_t h_page(httpd_req_t *r) {
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(r, PAGE, strlen(PAGE));
    return ESP_OK;
}
static esp_err_t h_scan(httpd_req_t *r) {
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Access-Control-Allow-Origin", "*");
    const char *j = scan_json();
    httpd_resp_send(r, j, strlen(j));
    return ESP_OK;
}
static esp_err_t h_save(httpd_req_t *r) {
    char buf[128] = {0};
    httpd_req_recv(r, buf, sizeof(buf) - 1);
    char *nl = strchr(buf, '\n');
    if (nl) *nl = '\0';
    wifi_config_save(buf, nl ? nl + 1 : "");
    httpd_resp_set_hdr(r, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(r, "OK", HTTPD_RESP_USE_STRLEN);
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
    return ESP_OK;
}

/* 注册配网路由到已有 HTTP 服务器 */
#include "esp_http_server.h"
void wifi_config_register(httpd_handle_t hd) {
    httpd_uri_t u[] = {
        {.uri="/wifi",      .method=HTTP_GET,  .handler=h_page, .user_ctx=NULL},
        {.uri="/wifi_scan", .method=HTTP_GET,  .handler=h_scan, .user_ctx=NULL},
        {.uri="/wifi_save", .method=HTTP_POST, .handler=h_save, .user_ctx=NULL},
    };
    for (int i = 0; i < 3; i++) httpd_register_uri_handler(hd, &u[i]);
    ESP_LOGI(TAG, "/wifi 配网页面已注册");
    printf("=== /wifi 配网页面: http://192.168.1.90/wifi ===\r\n");
}
