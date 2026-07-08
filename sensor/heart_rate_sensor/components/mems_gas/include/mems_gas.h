/*
 * JXD MEMS Digital Gas Sensor Driver — Software I2C (bit-banged)
 *
 * Each sensor gets its own SDA/SCL GPIO pair.  No address conflict.
 *
 * Compatible: JED101(VOC), JED103(H2), JED104(CO), JED105(NH3),
 *             JED106(H2S), JED107(Ethanol), JED109(Propane),
 *             JED110(Freon), JED112(NO2)
 *
 * I2C protocol (from datasheet):
 *   start -> 0x54 -> ACK -> 0xA1 -> ACK -> start -> 0x55 -> ACK
 *        -> DATA_H -> ACK -> DATA_L -> NACK -> stop
 *   Concentration = DATA_H * 256 + DATA_L
 */

#ifndef MEMS_GAS_H
#define MEMS_GAS_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── Sensor type labels ──────────────────────────────────────────── */

typedef enum {
    MEMS_GAS_VOC     = 1,
    MEMS_GAS_H2      = 2,
    MEMS_GAS_CO      = 3,
    MEMS_GAS_NH3     = 4,
    MEMS_GAS_H2S     = 5,
    MEMS_GAS_ETHANOL = 6,
    MEMS_GAS_PROPANE = 7,
    MEMS_GAS_FREON   = 8,
    MEMS_GAS_NO2     = 9,
} mems_gas_type_t;

/* ── Driver handle ───────────────────────────────────────────────── */

typedef struct {
    gpio_num_t     sda;
    gpio_num_t     scl;
    mems_gas_type_t type;
    uint32_t       warmup_deadline;  /* ms tick when sensor is ready */
    uint16_t       concentration;
    bool           online;
    bool           warmed;
} mems_gas_t;

/* ── API ─────────────────────────────────────────────────────────── */

/**
 * @brief  Init one gas sensor.  Configures SDA/SCL as open-drain GPIOs.
 *         Call once at startup.
 */
esp_err_t mems_gas_init(mems_gas_t *sensor, gpio_num_t sda, gpio_num_t scl,
                         mems_gas_type_t type);

/**
 * @brief  Read raw concentration (16-bit) from sensor.
 *         Enforces 30 s warm-up on first call after power-on.
 *
 * @return ESP_OK on success, error if communication fails.
 */
esp_err_t mems_gas_read(mems_gas_t *sensor, uint16_t *concentration);

/**
 * @brief  Zero-calibrate in clean air.
 *         Writes 0x32 + 0x0000 to the sensor.
 */
esp_err_t mems_gas_zero(mems_gas_t *sensor);

/**
 * @brief  Get human-readable name for the gas type.
 */
const char *mems_gas_name(mems_gas_type_t type);

/**
 * @brief  Get unit string.
 */
const char *mems_gas_unit(mems_gas_type_t type);

#ifdef __cplusplus
}
#endif

#endif /* MEMS_GAS_H */
