/*
 * ESPRESSIF MIT License (original base)
 * WiFi AP+STA - hardcoded credentials
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "lwip/ip4_addr.h"
#include "mdns.h"

extern uint16_t wifi_Mode;
char AP_wifi_SSID[30] = "Yahboom_ESP32_WIFI";
char AP_wifi_PASSWD[20] = "";
char wifi_SSID[20] = "YOUR_WIFI_SSID";
char wifi_PASSWD[20] = "YOUR_WIFI_PASSWORD";

uint8_t sta_ip_connect[4] = {0,0,0,0};
static uint8_t ip_data[40]="\0";
#define EXAMPLE_MAX_STA_CONN CONFIG_MAX_STA_CONN
#define EXAMPLE_IP_ADDR CONFIG_SERVER_IP
#define EXAMPLE_ESP_WIFI_AP_CHANNEL CONFIG_ESP_WIFI_AP_CHANNEL
#define EXAMPLE_ESP_MAXIMUM_RETRY CONFIG_ESP_MAXIMUM_RETRY

static const char *TAG = "camera wifi";
static int s_retry_num = 0;
static EventGroupHandle_t s_wifi_event_group = NULL;
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static void wifi_event_handler(void* arg, esp_event_base_t base, int32_t id, void* data) {
    switch(id) {
        case WIFI_EVENT_AP_STACONNECTED: {
            wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *)data;
            ESP_LOGI(TAG, "station:" MACSTR " join, AID=%d", MAC2STR(event->mac), event->aid);
            break;
        }
        case WIFI_EVENT_AP_STADISCONNECTED: {
            wifi_event_ap_stadisconnected_t *ds_event = (wifi_event_ap_stadisconnected_t *)data;
            ESP_LOGI(TAG, "station:" MACSTR "leave, AID=%d", MAC2STR(ds_event->mac), ds_event->aid);
            break;
        }
        case WIFI_EVENT_STA_START:
            ESP_LOGI(TAG, "WIFI_EVENT_STA_START");
            esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_DISCONNECTED:
            if (s_retry_num < EXAMPLE_ESP_MAXIMUM_RETRY) {
                esp_wifi_connect();
                s_retry_num++;
                ESP_LOGI(TAG, "retry to connect to the AP");
            } else {
                xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            }
            ESP_LOGI(TAG, "connect to the AP fail");
            break;
        default: break;
    }
}

static void ip_event_handler(void* arg, esp_event_base_t base, int32_t id, void* data) {
    ip_event_got_ip_t *event;
    switch(id) {
        case IP_EVENT_STA_GOT_IP:
            event = (ip_event_got_ip_t*)data;
            ESP_LOGI(TAG, "got ip:" IPSTR "\n", IP2STR(&event->ip_info.ip));
            sta_ip_connect[0] = esp_ip4_addr_get_byte(&event->ip_info.ip, 0);
            sta_ip_connect[1] = esp_ip4_addr_get_byte(&event->ip_info.ip, 1);
            sta_ip_connect[2] = esp_ip4_addr_get_byte(&event->ip_info.ip, 2);
            sta_ip_connect[3] = esp_ip4_addr_get_byte(&event->ip_info.ip, 3);
            s_retry_num = 0;
            xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
            break;
        default: break;
    }
}

void wifi_init_softap(esp_netif_t * netif) {
    if (strcmp(EXAMPLE_IP_ADDR, "192.168.4.1")) {
        int a, b, c, d;
        sscanf(EXAMPLE_IP_ADDR, "%d.%d.%d.%d", &a, &b, &c, &d);
        esp_netif_ip_info_t ip_info;
        IP4_ADDR(&ip_info.ip, a, b, c, d);
        IP4_ADDR(&ip_info.gw, a, b, c, d);
        IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
        ESP_ERROR_CHECK(esp_netif_dhcps_stop(netif));
        ESP_ERROR_CHECK(esp_netif_set_ip_info(netif, &ip_info));
        ESP_ERROR_CHECK(esp_netif_dhcps_start(netif));
    }
    wifi_config_t wifi_config = {
        .ap.ssid_len = 0,
        .ap.channel = 1,
        .ap.authmode = WIFI_AUTH_WPA2_PSK,
        .ap.max_connection = 4,
        .ap.beacon_interval = 100,
    };
    sprintf((char *)wifi_config.sta.ssid,"%s",(char *)AP_wifi_SSID);
    sprintf((char *)wifi_config.sta.password,"%s",(char *)AP_wifi_PASSWD);
    wifi_config.ap.ssid_len = strlen((char *)wifi_config.ap.ssid);

    if (strlen(AP_wifi_PASSWD) == 0) wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    if (strlen(EXAMPLE_ESP_WIFI_AP_CHANNEL)) {
        int channel; sscanf(EXAMPLE_ESP_WIFI_AP_CHANNEL, "%d", &channel);
        wifi_config.ap.channel = channel;
    }
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_LOGI(TAG, "wifi_init_softap finished.SSID:%s password:%s", AP_wifi_SSID, AP_wifi_PASSWD);
}

void wifi_init_sta() {
    wifi_config_t wifi_config = {0};
    sprintf((char *)wifi_config.sta.ssid,"%s",(char *)wifi_SSID);
    sprintf((char *)wifi_config.sta.password,"%s",(char *)wifi_PASSWD);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_LOGI(TAG, "wifi_init_sta finished. SSID:%s", wifi_SSID);
}

void app_mywifi_main() {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    wifi_mode_t mode = WIFI_MODE_STA;
    mode = WIFI_MODE_APSTA;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &ip_event_handler, NULL));
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(mode));

    if (mode & WIFI_MODE_AP) {
        esp_netif_t * ap_netif = esp_netif_create_default_wifi_ap();
        wifi_init_softap(ap_netif);
    }
    if (mode & WIFI_MODE_STA) {
        esp_netif_create_default_wifi_sta();
        wifi_init_sta();
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_LOGI(TAG, "wifi init finished.");

    if (mode & WIFI_MODE_STA) {
        xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
    }
    vEventGroupDelete(s_wifi_event_group);
    s_wifi_event_group = NULL;
}
