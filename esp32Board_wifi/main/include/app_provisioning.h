#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "esp_err.h"

/**
 * @brief Read saved WiFi credentials from NVS.
 * @param ssid_out  Output buffer, must be at least 33 bytes
 * @param pass_out  Output buffer, must be at least 65 bytes
 * @return ESP_OK if both SSID and password found, ESP_ERR_NOT_FOUND otherwise
 */
esp_err_t app_provisioning_load_creds(char *ssid_out, char *pass_out);

/**
 * @brief Save WiFi credentials to NVS.
 * @param ssid   SSID string (max 32 chars)
 * @param pass   Password string (max 64 chars)
 * @return ESP_OK on success
 */
esp_err_t app_provisioning_save_creds(const char *ssid, const char *pass);

/**
 * @brief Enter SoftAP provisioning mode.
 * Starts AP with SSID "Yahboom_Config_XXXX", DNS captive portal,
 * and HTTP config server. Saves credentials and calls esp_restart()
 * on successful provisioning.
 */
void app_provisioning_run(void);

#ifdef __cplusplus
}
#endif
