/*
 * AS6221 High-Accuracy Digital Temperature Sensor Driver
 *
 * Hardware I2C (I2C_NUM_1), 100 kHz standard mode.
 *
 * I2C address: 0x48 (7-bit), AS6221T fixed.
 *
 * Accuracy:  ±0.09°C (0°C to 65°C)
 * Resolution: 0.0078125°C/LSB  (1/128 °C)
 * Data format: 12-bit signed, MSB-aligned in 16-bit register
 *
 * Reference: AS6221 DS000751
 */

#ifndef AS6221_H
#define AS6221_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── I2C constants ──────────────────────────────────────────────────── */

#define AS6221_I2C_ADDR      0x48    /* 7-bit, AS6221T fixed */

/* ── Register map ───────────────────────────────────────────────────── */

#define AS6221_REG_TVAL      0x00    /* Temperature value (r/o), 2 bytes */
#define AS6221_REG_CONFIG    0x01    /* Configuration (r/w), 2 bytes */
#define AS6221_REG_TLOW      0x02    /* Low temp threshold (r/w), 2 bytes */
#define AS6221_REG_THIGH     0x03    /* High temp threshold (r/w), 2 bytes */

/* ── Configuration register bits (0x01) ─────────────────────────────── */

#define AS6221_CONFIG_CF     0x8000  /* Conversion finished flag (r/o) */
#define AS6221_CONFIG_AL     0x2000  /* Alert flag (r/o) */
#define AS6221_CONFIG_CR_MASK 0x0C00 /* Conversion rate mask */
#define AS6221_CONFIG_CR_0_25 0x0000 /* 0.25 conv/s */
#define AS6221_CONFIG_CR_0_5  0x0400 /* 0.5  conv/s */
#define AS6221_CONFIG_CR_1    0x0800 /* 1    conv/s (default) */
#define AS6221_CONFIG_CR_2    0x0C00 /* 2    conv/s */
#define AS6221_CONFIG_CM      0x0200 /* 0=continuous (default), 1=single-shot */
#define AS6221_CONFIG_IM      0x0100 /* Interrupt mode */
#define AS6221_CONFIG_POL     0x0080 /* Alert polarity */
#define AS6221_CONFIG_CE      0x0040 /* Comparator/interrupt mode */
#define AS6221_CONFIG_CS      0x0020 /* Conversion start (single-shot, auto-cleared) */
#define AS6221_CONFIG_SB      0x0004 /* Shutdown */
#define AS6221_CONFIG_SM      0x0002 /* SMBus timeout enable */
#define AS6221_CONFIG_EM      0x0001 /* Extended mode */

/* ── Driver handle ──────────────────────────────────────────────────── */

typedef struct {
    bool       online;
    float      temperature;   /* Latest reading, °C */
} as6221_t;

/* ── API ────────────────────────────────────────────────────────────── */

/**
 * @brief  Init AS6221 on software I2C.
 *
 * @param sensor   [out] Driver handle
 * @param sda_gpio SDA pin
 * @param scl_gpio SCL pin
 * @return ESP_OK on success
 */
esp_err_t as6221_init(as6221_t *sensor, gpio_num_t sda_gpio, gpio_num_t scl_gpio);

/**
 * @brief  Read temperature.  Blocking ~1ms.
 *
 * @param sensor Initialised handle
 * @return Temperature in °C, or -999.0f on error
 */
float as6221_read_temperature(as6221_t *sensor);

/**
 * @brief  Write to the config register.
 *
 * @param sensor Handle
 * @param config  16-bit config value
 * @return ESP_OK on success
 */
esp_err_t as6221_write_config(as6221_t *sensor, uint16_t config);

/**
 * @brief  Read the config register.
 *
 * @param sensor Handle
 * @param config [out] 16-bit config value
 * @return ESP_OK on success
 */
esp_err_t as6221_read_config(as6221_t *sensor, uint16_t *config);

/**
 * @brief  Read raw temperature register value (for debugging).
 */
esp_err_t as6221_read_raw(as6221_t *sensor, uint16_t *raw);

/**
 * @brief  Scan I2C bus for devices. Prints all addresses that ACK.
 *         Call from app code for debugging.
 */
void as6221_scan_bus(as6221_t *sensor);

#ifdef __cplusplus
}
#endif

#endif /* AS6221_H */
