/*
 * MAX30102 Heart Rate & SpO2 Sensor Driver for ESP-IDF
 *
 * I2C Address: 0x57 (7-bit)
 * Part ID:     0x15
 *
 * Pin wiring:
 *   SDA → GPIO8
 *   SCL → GPIO9
 *   VIN → 3V3
 *   GND → GND
 *   INT → (reserved, not connected)
 *
 * Uses legacy I2C driver (driver/i2c.h).
 */

#ifndef MAX30102_H
#define MAX30102_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/i2c.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── I2C / Sensor constants ────────────────────────────────────────── */

#define MAX30102_I2C_ADDR       0x57    /* 7-bit address */
#define MAX30102_PART_ID        0x15    /* Expected part ID */

/* ── Register map ──────────────────────────────────────────────────── */

#define MAX30102_REG_INT_STATUS_1   0x00
#define MAX30102_REG_INT_STATUS_2   0x01
#define MAX30102_REG_INT_ENABLE_1   0x02
#define MAX30102_REG_INT_ENABLE_2   0x03

#define MAX30102_REG_FIFO_WR_PTR    0x04
#define MAX30102_REG_OVF_COUNTER    0x05
#define MAX30102_REG_FIFO_RD_PTR    0x06
#define MAX30102_REG_FIFO_DATA      0x07

#define MAX30102_REG_FIFO_CONFIG    0x08
#define MAX30102_REG_MODE_CONFIG    0x09
#define MAX30102_REG_SPO2_CONFIG    0x0A

#define MAX30102_REG_LED1_PA        0x0C  /* Red LED pulse amplitude */
#define MAX30102_REG_LED2_PA        0x0D  /* IR  LED pulse amplitude */
#define MAX30102_REG_LED3_PA        0x0E  /* Green (not used) */

#define MAX30102_REG_MULTI_LED1     0x11
#define MAX30102_REG_MULTI_LED2     0x12

#define MAX30102_REG_TEMP_INTEGER   0x1F
#define MAX30102_REG_TEMP_FRACTION  0x20
#define MAX30102_REG_TEMP_CONFIG    0x21

#define MAX30102_REG_PART_ID        0xFF  /* Should read 0x15 */

/* ── Mode Configuration (0x09) ─────────────────────────────────────── */

#define MAX30102_MODE_SHUTDOWN      0x80
#define MAX30102_MODE_RESET         0x40
#define MAX30102_MODE_HR            0x02  /* Heart Rate mode (Red only) */
#define MAX30102_MODE_SPO2          0x03  /* SpO2 mode (Red + IR) */
#define MAX30102_MODE_MULTI_LED     0x07  /* Multi-LED mode */

/* ── SpO2 Configuration (0x0A) ─────────────────────────────────────── */

#define MAX30102_SPO2_ADC_15BIT     0x00  /* 15.63 ps/pulse width */
#define MAX30102_SPO2_ADC_16BIT     0x04
#define MAX30102_SPO2_ADC_17BIT     0x08
#define MAX30102_SPO2_ADC_18BIT     0x0C

#define MAX30102_SPO2_SR_50         0x00  /* 50  Hz sample rate */
#define MAX30102_SPO2_SR_100        0x04  /* 100 Hz */
#define MAX30102_SPO2_SR_200        0x08  /* 200 Hz */
#define MAX30102_SPO2_SR_400        0x0C  /* 400 Hz */
#define MAX30102_SPO2_SR_800        0x10  /* 800 Hz */
#define MAX30102_SPO2_SR_1000       0x14  /* 1000 Hz */
#define MAX30102_SPO2_SR_1600       0x18  /* 1600 Hz */
#define MAX30102_SPO2_SR_3200       0x1C  /* 3200 Hz */

#define MAX30102_SPO2_PW_69         0x00  /* 68.95 us  pulse width (15-bit) */
#define MAX30102_SPO2_PW_118        0x01  /* 117.78 us */
#define MAX30102_SPO2_PW_215        0x02  /* 215.44 us */
#define MAX30102_SPO2_PW_411        0x03  /* 410.75 us */

/* ── FIFO Configuration (0x08) ─────────────────────────────────────── */

#define MAX30102_FIFO_SMP_AVE_1     0x00
#define MAX30102_FIFO_SMP_AVE_2     0x20
#define MAX30102_FIFO_SMP_AVE_4     0x40
#define MAX30102_FIFO_SMP_AVE_8     0x60
#define MAX30102_FIFO_SMP_AVE_16    0x80
#define MAX30102_FIFO_SMP_AVE_32    0xA0
#define MAX30102_FIFO_ROLLOVER_EN   0x10
#define MAX30102_FIFO_ALMOST_FULL   0x0F

/* ── FIFO depth ────────────────────────────────────────────────────── */

#define MAX30102_FIFO_DEPTH     32

/* ── Data structures ───────────────────────────────────────────────── */

typedef struct {
    uint32_t red;
    uint32_t ir;
} max30102_sample_t;

typedef struct {
    i2c_port_t port;
    uint8_t    buf[6];
} max30102_t;

/* ── API ───────────────────────────────────────────────────────────── */

/**
 * @brief  Initialize MAX30102 on I2C port (I2C driver must already be installed).
 *         Probes Part ID register to confirm the sensor is present.
 *
 * @param sensor  [out] Driver handle
 * @param port    I2C port number (e.g. I2C_NUM_0)
 * @return ESP_OK on success
 */
esp_err_t max30102_init(max30102_t *sensor, i2c_port_t port);

/**
 * @brief  Soft-reset and configure into SpO2 mode.
 *         100 Hz, 18-bit ADC, 411 us pulse, ~7.4 mA LED.
 */
esp_err_t max30102_configure(max30102_t *sensor);

/** @brief  Read one sample (red + ir) from FIFO. */
esp_err_t max30102_read_sample(max30102_t *sensor, max30102_sample_t *sample);

/** @brief  Get available unread samples in FIFO. */
esp_err_t max30102_available_samples(max30102_t *sensor, int *count);

/** @brief  Read on-board die temperature (Celsius). */
esp_err_t max30102_read_temperature(max30102_t *sensor, float *temp);

/** @brief  Read a single 8-bit register. */
esp_err_t max30102_read_reg(max30102_t *sensor, uint8_t reg, uint8_t *value);

/** @brief  Write a single 8-bit register. */
esp_err_t max30102_write_reg(max30102_t *sensor, uint8_t reg, uint8_t value);

#ifdef __cplusplus
}
#endif

#endif /* MAX30102_H */
