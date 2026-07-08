#include "yahboom_camera.h"
#include "app_mywifi.h"
#include "app_myhttpd.hpp"
#include "app_mymdns.h"

#include "esp_log.h"
#include "esp_system.h"

#include "my_usart.h"
#include "my_usart1_user.h"
#include "my_user_iic.h"
#include "mykey.h"
#include <cstring>

/* C 模块 */
extern "C" {
    bool wifi_config_is_set(void);
    void wifi_config_load(void);
    void wifi_config_register(void *hd);
}
/* app_myhttpd.cpp 中的 HTTP 服务器句柄 */
#include "esp_http_server.h"
extern httpd_handle_t camera_httpd;

static QueueHandle_t xQueueAIFrame = NULL;
static QueueHandle_t xQueueAIUSERFrame = NULL;
static QueueHandle_t xQueuemyvirtualKey = NULL;

static const char TAG[] = "main_AI_version";
char Version[] = "AI_V1.5.1";
uint16_t wifi_Mode = 2;
extern uint8_t sta_ip_connect[4];


extern "C" void app_main(void)
{
    uint8_t ver_data[50]="\0";

    xQueueAIFrame = xQueueCreate(2, sizeof(camera_fb_t *));
    xQueueAIUSERFrame = xQueueCreate(2, sizeof(camera_fb_t *));
    xQueuemyvirtualKey = xQueueCreate(1, sizeof(int *));

    My_Uart1_user_Init(xQueuemyvirtualKey);

    /* 如果 NVS 中有配网记录, 覆盖硬编码的 WiFi 凭据 */
    if (wifi_config_is_set()) wifi_config_load();

    app_mywifi_main();

    my_register_camera(PIXFORMAT_RGB565, FRAMESIZE_QVGA, 2, xQueueAIFrame);
    app_mymdns_main();

    register_httpd(xQueueAIFrame, NULL, true);

    My_Uart_Init(xQueuemyvirtualKey);

    sprintf((char*)ver_data,"YAHBOOM Board Ver:%s\r\n",Version);
    Uart_Send_Data(ver_data,strlen((char*)ver_data));

    sprintf((char*)ver_data,"sta_ip:%d.%d.%d.%d\r\n",sta_ip_connect[0],sta_ip_connect[1],sta_ip_connect[2],sta_ip_connect[3]);
    Uart_Send_Data(ver_data,strlen((char*)ver_data));

    sprintf((char*)ver_data,"ap_ip:192.168.4.1\r\n");
    Uart_Send_Data(ver_data,strlen((char*)ver_data));

    /* 在已有 HTTP 服务器上注册配网路由 /wifi */
    wifi_config_register(camera_httpd);

}
