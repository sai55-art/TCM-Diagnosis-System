/*
 * AS6221 High-Accuracy Temperature Sensor Driver — Hardware I2C
 *
 * Uses I2C_NUM_1 on configurable GPIOs (default 13=SDA, 14=SCL).
 * Same driver/i2c.h API as MAX30102.
 */

#include "as6221.h"
#include <stddef.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/i2c.h"

static const char *TAG = "as6221";

#define I2C_FREQ_HZ  100000  /* 100 kHz standard mode */

/* ── Hardware I2C init ──────────────────────────────────────────────── */

static esp_err_t i2c_hw_init(gpio_num_t sda, gpio_num_t scl)
{
    i2c_config_t conf = {
        .mode             = I2C_MODE_MASTER,
        .sda_io_num       = sda,
        .scl_io_num       = scl,
        .sda_pullup_en    = GPIO_PULLUP_ENABLE,
        .scl_pullup_en    = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };
    esp_err_t ret = i2c_param_config(I2C_NUM_1, &conf);
    if (ret != ESP_OK) return ret;
    return i2c_driver_install(I2C_NUM_1, I2C_MODE_MASTER, 0, 0, 0);
}

/* ── Register read/write ────────────────────────────────────────────── */

static esp_err_t read_reg_16(uint8_t reg, uint16_t *val)
{
    uint8_t data[2] = {0};
    esp_err_t ret = i2c_master_write_read_device(
        I2C_NUM_1,
        AS6221_I2C_ADDR,
        &reg, 1,
        data, 2,
        pdMS_TO_TICKS(100));
    if (ret != ESP_OK) return ret;
    *val = ((uint16_t)data[0] << 8) | data[1];
    return ESP_OK;
}

static esp_err_t write_reg_16(uint8_t reg, uint16_t val)
{
    uint8_t buf[3] = { reg, (uint8_t)(val >> 8), (uint8_t)(val & 0xFF) };
    return i2c_master_write_to_device(
        I2C_NUM_1,
        AS6221_I2C_ADDR,
        buf, 3,
        pdMS_TO_TICKS(100));
}

/* ── Probe ──────────────────────────────────────────────────────────── */

static bool probe(void)
{
    uint16_t cfg;
    if (read_reg_16(AS6221_REG_CONFIG, &cfg) == ESP_OK) {
        ESP_LOGI(TAG, "probe OK at 0x%02X, raw_config=0x%04X",
                 AS6221_I2C_ADDR, cfg);
        return true;
    }
    return false;
}

/* ── Public API ─────────────────────────────────────────────────────── */

esp_err_t as6221_init(as6221_t *sensor, gpio_num_t sda_gpio, gpio_num_t scl_gpio)
{
    if (!sensor) return ESP_ERR_INVALID_ARG;

    sensor->online = false;
    sensor->temperature = 0.0f;

    /* Init hardware I2C */
    esp_err_t ret = i2c_hw_init(sda_gpio, scl_gpio);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Probe */
    if (!probe()) {
        ESP_LOGW(TAG, "not found at 0x%02X (SDA=GPIO%d, SCL=GPIO%d)",
                 AS6221_I2C_ADDR, sda_gpio, scl_gpio);
        return ESP_ERR_TIMEOUT;
    }

    /*
     * Configure: continuous mode, 2 conv/s, no shutdown.
     * 0x0C00 = CR=11 (2 conv/s), CM=0 (continuous), everything else 0.
     */
    uint16_t cfg = AS6221_CONFIG_CR_2;
    ret = write_reg_16(AS6221_REG_CONFIG, cfg);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "write config failed");
        return ret;
    }

    uint16_t readback;
    if (read_reg_16(AS6221_REG_CONFIG, &readback) == ESP_OK) {
        ESP_LOGI(TAG, "config: wrote=0x%04X readback=0x%04X", cfg, readback);
    }

    /* Wait for first conversion */
    vTaskDelay(pdMS_TO_TICKS(10));

    sensor->online = true;
    ESP_LOGI(TAG, "ready (SDA=GPIO%d, SCL=GPIO%d)", sda_gpio, scl_gpio);
    return ESP_OK;
}

float as6221_read_temperature(as6221_t *sensor)
{
    if (!sensor || !sensor->online) return -999.0f;

    uint16_t raw;
    if (read_reg_16(AS6221_REG_TVAL, &raw) != ESP_OK) {
        ESP_LOGW(TAG, "read temp failed");
        return -999.0f;
    }

    float temp = (float)((int16_t)raw) / 128.0f;
    sensor->temperature = temp;

    static bool first = true;
    if (first) {
        ESP_LOGI(TAG, "first temp: raw=0x%04X (%d) -> %.3f C",
                 raw, (int16_t)raw, (double)temp);
        first = false;
    }
    return temp;
}

esp_err_t as6221_write_config(as6221_t *sensor, uint16_t config)
{
    if (!sensor || !sensor->online) return ESP_ERR_INVALID_STATE;
    return write_reg_16(AS6221_REG_CONFIG, config);
}

esp_err_t as6221_read_config(as6221_t *sensor, uint16_t *config)
{
    if (!sensor || !sensor->online) return ESP_ERR_INVALID_ARG;
    return read_reg_16(AS6221_REG_CONFIG, config);
}

esp_err_t as6221_read_raw(as6221_t *sensor, uint16_t *raw)
{
    if (!sensor || !sensor->online) return ESP_ERR_INVALID_ARG;
    return read_reg_16(AS6221_REG_TVAL, raw);
}

/* ── I2C bus scanner (uses hardware I2C) ────────────────────────────── */

void as6221_scan_bus(as6221_t *sensor)
{
    if (!sensor) return;

    ESP_LOGI(TAG, "=== I2C scan (I2C_NUM_1) ===");

    int found = 0;
    for (int addr = 1; addr < 127; addr++) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (uint8_t)(addr << 1), true);
        i2c_master_stop(cmd);
        esp_err_t ret = i2c_master_cmd_begin(I2C_NUM_1, cmd, pdMS_TO_TICKS(20));
        i2c_cmd_link_delete(cmd);

        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "  found at 0x%02X", addr);
            found++;
        }
    }

    if (found == 0) {
        ESP_LOGW(TAG, "  NO devices found!");
    }
    ESP_LOGI(TAG, "=== scan complete: %d device(s) ===", found);
}
