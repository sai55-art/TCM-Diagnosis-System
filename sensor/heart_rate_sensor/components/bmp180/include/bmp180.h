/*
 * BMP180 / BMP085 Temperature, Pressure & Altitude Sensor Driver
 *
 * Software I2C (bit-banged), independent GPIO pair.
 * I2C address: 0x77 (7-bit), ADD0 floating.
 *
 * Wiring: SDA=GPIO12, SCL=GPIO13, VCC=3.3V, GND=GND, ADD0/ALT=NC
 */

#ifndef BMP180_H
#define BMP180_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    gpio_num_t sda;
    gpio_num_t scl;
    uint8_t    addr;   /* working I2C address (0x76 or 0x77) */
    bool       online;

    /* calibration coefficients (read once at init) */
    int16_t  ac1, ac2, ac3, b1, b2, mb, mc, md;
    uint16_t ac4, ac5, ac6;

    /* latest readings */
    float temperature;   /* deg C */
    float pressure;      /* Pa */
    float altitude;      /* m (relative to sea level) */
} bmp180_t;

/**
 * @brief  Init BMP180. Reads calibration data, probes I2C.
 *
 * @param sensor   [out] driver handle
 * @param sda_gpio SDA pin
 * @param scl_gpio SCL pin
 * @return ESP_OK on success
 */
esp_err_t bmp180_init(bmp180_t *sensor, gpio_num_t sda_gpio, gpio_num_t scl_gpio);

/**
 * @brief  Read temperature, pressure and compute altitude.
 *         Blocking ~10ms. Call every 1-5 seconds.
 *
 * @param sensor  Initialised handle
 * @return ESP_OK on success
 */
esp_err_t bmp180_read(bmp180_t *sensor);

#ifdef __cplusplus
}
#endif

#endif /* BMP180_H */
