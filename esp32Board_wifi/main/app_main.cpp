#include "yahboom_camera.h"
#include "app_mywifi.h"
#include "app_myhttpd.hpp"
#include "app_mymdns.h"
#include "app_provisioning.h"

#include "esp_log.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "driver/spi_common.h"
#include "esp_chip_info.h"
#include "esp_system.h"
#include "esp_flash.h"

#include "my_usart.h"
#include "my_usart1_user.h"
#include "my_user_iic.h"
#include "mykey.h"
#include <cstring>


static QueueHandle_t xQueueAIFrame = NULL;
static QueueHandle_t xQueueAIUSERFrame = NULL;
static QueueHandle_t xQueuemyvirtualKey = NULL;

static const char TAG[] = "main_AI_version";
char Version[] = "AI_V1.5.1";
uint16_t wifi_Mode = 2; 
extern uint8_t sta_ip_connect[4];


extern "C" void app_main(void)
{
    // Wait for USB Serial/JTAG to enumerate after reset so logs are not lost
    vTaskDelay(pdMS_TO_TICKS(2000));

    ESP_LOGI("boot", "========== Yahboom AI Board %s booting ==========", Version);

    uint8_t ver_data[50] = "\0";

    xQueueAIFrame = xQueueCreate(2, sizeof(camera_fb_t *));
    xQueueAIUSERFrame = xQueueCreate(2, sizeof(camera_fb_t *));
    xQueuemyvirtualKey = xQueueCreate(1, sizeof(int *));

    ESP_LOGI("boot", "Queues created, init UART1...");
    My_Uart1_user_Init(xQueuemyvirtualKey); // UART1 初始化

    // ── NVS 初始化（WiFi 和配网都需要）──
    ESP_LOGI("boot", "Init NVS...");
    app_mywifi_nvs_init();

    // ── ESP netif + event loop 初始化（整个生命周期调用一次）──
    ESP_LOGI("boot", "Init netif + event loop...");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // ── 配网判断 ──
    char saved_ssid[33] = {0};
    char saved_pass[65] = {0};
    bool wifi_connected = false;

    if (app_provisioning_load_creds(saved_ssid, saved_pass) == ESP_OK) {
        ESP_LOGI("boot", "Saved WiFi found: %s, connecting...", saved_ssid);
        wifi_connected = app_mywifi_connect_sta(saved_ssid, saved_pass);
        ESP_LOGI("boot", "STA connect result: %s", wifi_connected ? "OK" : "FAIL");
    } else {
        ESP_LOGI("boot", "No saved WiFi credentials in NVS");
    }

    if (!wifi_connected) {
        ESP_LOGI("boot", "Entering provisioning mode...");
        app_provisioning_run();
        // app_provisioning_run() will call esp_restart() on success, never return here
        return;
    }

    ESP_LOGI("boot", "WiFi OK, starting camera...");
    // ── 正常模式：WiFi 已连接，启动摄像头和服务器 ──
    my_register_camera(PIXFORMAT_RGB565, FRAMESIZE_QVGA, 2, xQueueAIFrame);
    app_mymdns_main();

    register_httpd(xQueueAIFrame, NULL, true); // 图传服务

    My_Uart_Init(xQueuemyvirtualKey);

    // 打印版本号和 IP
    sprintf((char *)ver_data, "YAHBOOM Board Ver:%s\r\n", Version);
    Uart_Send_Data(ver_data, strlen((char *)ver_data));

    sprintf((char *)ver_data, "sta_ip:%d.%d.%d.%d\r\n",
            sta_ip_connect[0], sta_ip_connect[1], sta_ip_connect[2], sta_ip_connect[3]);
    Uart_Send_Data(ver_data, strlen((char *)ver_data));

    sprintf((char *)ver_data, "ap_ip:192.168.4.1\r\n");
    Uart_Send_Data(ver_data, strlen((char *)ver_data));
}
