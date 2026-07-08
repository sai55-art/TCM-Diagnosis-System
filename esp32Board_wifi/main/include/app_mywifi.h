#pragma once

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize NVS flash (must be called before any WiFi operations)
 */
esp_err_t app_mywifi_nvs_init(void);

/**
 * @brief Initialize STA WiFi and connect with given credentials
 * @param ssid       Target AP SSID
 * @param password   Target AP password
 * @return true if connected, false on failure
 */
bool app_mywifi_connect_sta(const char *ssid, const char *password);

/**
 * @brief Legacy: full WiFi init (AP+STA with hardcoded credentials).
 * Kept for backward compatibility.
 */
void app_mywifi_main(void);

/**
 * @brief Configure and start SoftAP with given SSID and password.
 * @param ap_ssid     AP SSID (if NULL or empty, uses default "Yahboom_ESP32_WIFI")
 * @param ap_password AP password (if NULL or empty, AP is open)
 */
void app_mywifi_init_softap(const char *ap_ssid, const char *ap_password);

#ifdef __cplusplus
}
#endif
