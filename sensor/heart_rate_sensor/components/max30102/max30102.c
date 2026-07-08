/*
 * MAX30102 Driver Implementation  (legacy I2C API)
 */

#include "max30102.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "max30102";

/* ── Low-level I2C helpers ─────────────────────────────────────────── */

esp_err_t max30102_read_reg(max30102_t *sensor, uint8_t reg, uint8_t *value)
{
    return i2c_master_write_read_device(
        sensor->port,
        MAX30102_I2C_ADDR,
        &reg, 1,
        value, 1,
        pdMS_TO_TICKS(100));
}

esp_err_t max30102_write_reg(max30102_t *sensor, uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = { reg, value };
    return i2c_master_write_to_device(
        sensor->port,
        MAX30102_I2C_ADDR,
        buf, 2,
        pdMS_TO_TICKS(100));
}

/* ── Init / probe ──────────────────────────────────────────────────── */

esp_err_t max30102_init(max30102_t *sensor, i2c_port_t port)
{
    if (!sensor) return ESP_ERR_INVALID_ARG;

    sensor->port = port;

    /* Probe: read Part ID */
    uint8_t part_id = 0;
    esp_err_t ret = max30102_read_reg(sensor, MAX30102_REG_PART_ID, &part_id);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Cannot read Part ID (I2C error): %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "Check wiring: SDA=GPIO8, SCL=GPIO9, VIN=3V3, GND=GND");
        return ret;
    }

    ESP_LOGI(TAG, "Part ID = 0x%02X (expected 0x%02X for MAX30102)", part_id, MAX30102_PART_ID);

    if (part_id != MAX30102_PART_ID) {
        ESP_LOGW(TAG, "Part ID mismatch (%02X vs %02X) — but continuing", part_id, MAX30102_PART_ID);
    }

    return ESP_OK;
}

/* ── Configure ─────────────────────────────────────────────────────── */

esp_err_t max30102_configure(max30102_t *sensor)
{
    esp_err_t ret;

    /* 1. Reset */
    ret = max30102_write_reg(sensor, MAX30102_REG_MODE_CONFIG, MAX30102_MODE_RESET);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(50));

    int timeout = 50;
    uint8_t val;
    do {
        vTaskDelay(pdMS_TO_TICKS(10));
        ret = max30102_read_reg(sensor, MAX30102_REG_MODE_CONFIG, &val);
        if (ret != ESP_OK) return ret;
    } while ((val & MAX30102_MODE_RESET) && --timeout);

    if (timeout == 0) {
        ESP_LOGE(TAG, "Reset timed out");
        return ESP_ERR_TIMEOUT;
    }

    /* 2. FIFO: 4-sample avg, rollover, almost-full at 17 */
    ret = max30102_write_reg(sensor, MAX30102_REG_FIFO_CONFIG,
                              MAX30102_FIFO_SMP_AVE_4 |
                              MAX30102_FIFO_ROLLOVER_EN |
                              17);
    if (ret != ESP_OK) return ret;

    /* 3. SpO2: 18-bit ADC, 100 Hz, 411 us pulse */
    ret = max30102_write_reg(sensor, MAX30102_REG_SPO2_CONFIG,
                              MAX30102_SPO2_ADC_18BIT |
                              MAX30102_SPO2_SR_100 |
                              MAX30102_SPO2_PW_411);
    if (ret != ESP_OK) return ret;

    /* 4. LED currents: 0x0F (~3.2 mA) — lower to avoid ADC saturation */
    ret = max30102_write_reg(sensor, MAX30102_REG_LED1_PA, 0x0F);
    if (ret != ESP_OK) return ret;
    ret = max30102_write_reg(sensor, MAX30102_REG_LED2_PA, 0x0F);
    if (ret != ESP_OK) return ret;

    /* 5. Multi-LED: slot1=Red, slot2=IR */
    ret = max30102_write_reg(sensor, MAX30102_REG_MULTI_LED1, 0x21);
    if (ret != ESP_OK) return ret;
    ret = max30102_write_reg(sensor, MAX30102_REG_MULTI_LED2, 0x00);
    if (ret != ESP_OK) return ret;

    /* 6. Clear FIFO */
    max30102_write_reg(sensor, MAX30102_REG_FIFO_WR_PTR, 0);
    max30102_write_reg(sensor, MAX30102_REG_OVF_COUNTER, 0);
    max30102_write_reg(sensor, MAX30102_REG_FIFO_RD_PTR, 0);

    /* 7. SpO2 mode */
    ret = max30102_write_reg(sensor, MAX30102_REG_MODE_CONFIG, MAX30102_MODE_SPO2);
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "Configured: SpO2 mode, 100 Hz, 18-bit, LED 7.4 mA");
    return ESP_OK;
}

/* ── FIFO helpers ──────────────────────────────────────────────────── */

esp_err_t max30102_available_samples(max30102_t *sensor, int *count)
{
    uint8_t wr_ptr, rd_ptr;
    esp_err_t ret;

    ret = max30102_read_reg(sensor, MAX30102_REG_FIFO_WR_PTR, &wr_ptr);
    if (ret != ESP_OK) return ret;
    ret = max30102_read_reg(sensor, MAX30102_REG_FIFO_RD_PTR, &rd_ptr);
    if (ret != ESP_OK) return ret;

    *count = (wr_ptr - rd_ptr) & (MAX30102_FIFO_DEPTH - 1);
    return ESP_OK;
}

/* ── Read sample ───────────────────────────────────────────────────── */

esp_err_t max30102_read_sample(max30102_t *sensor, max30102_sample_t *sample)
{
    int avail;
    esp_err_t ret = max30102_available_samples(sensor, &avail);
    if (ret != ESP_OK) return ret;
    if (avail == 0) return ESP_ERR_NOT_FOUND;

    uint8_t reg = MAX30102_REG_FIFO_DATA;
    ret = i2c_master_write_read_device(
        sensor->port,
        MAX30102_I2C_ADDR,
        &reg, 1,
        sensor->buf, 6,
        pdMS_TO_TICKS(100));
    if (ret != ESP_OK) return ret;

    /* Parse 6 bytes -> 2 channels x 3 bytes each, masked to 18 bits */
    sample->red = ((uint32_t)(sensor->buf[0] & 0x03) << 16) |
                  ((uint32_t)(sensor->buf[1])        << 8)  |
                   (uint32_t)(sensor->buf[2]);
    sample->ir  = ((uint32_t)(sensor->buf[3] & 0x03) << 16) |
                  ((uint32_t)(sensor->buf[4])        << 8)  |
                   (uint32_t)(sensor->buf[5]);

    return ESP_OK;
}

/* ── Temperature ───────────────────────────────────────────────────── */

esp_err_t max30102_read_temperature(max30102_t *sensor, float *temp)
{
    uint8_t tint, tfrac;
    esp_err_t ret;

    ret = max30102_read_reg(sensor, MAX30102_REG_TEMP_INTEGER, &tint);
    if (ret != ESP_OK) return ret;
    ret = max30102_read_reg(sensor, MAX30102_REG_TEMP_FRACTION, &tfrac);
    if (ret != ESP_OK) return ret;

    *temp = (float)(int8_t)tint + (float)tfrac * 0.0625f;
    return ESP_OK;
}
