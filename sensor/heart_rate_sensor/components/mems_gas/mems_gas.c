/*
 * JXD MEMS Digital Gas Sensor Driver — Software I2C
 *
 * Based on LibDriver JED1XX (official, working implementation)
 *
 * I2C: 7-bit address = 0x54
 * Read:  write 0xA1, read 2 bytes → raw
 * ppm = raw / 10000.0 * type_number
 */

#include "mems_gas.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "mems_gas";

/* ── Software I2C ────────────────────────────────────────────────── */

static void sda_out(mems_gas_t *s)
{ gpio_set_direction(s->sda, GPIO_MODE_OUTPUT_OD); gpio_set_level(s->sda, 1); }
static void sda_in(mems_gas_t *s)
{ gpio_set_direction(s->sda, GPIO_MODE_INPUT); }

static void i2c_delay(void) { esp_rom_delay_us(10); }  /* ~50kbps, tolerant */

static void i2c_start(mems_gas_t *s)
{
    sda_out(s); gpio_set_level(s->sda, 1); gpio_set_level(s->scl, 1);
    i2c_delay(); gpio_set_level(s->sda, 0); i2c_delay(); gpio_set_level(s->scl, 0);
}
static void i2c_stop(mems_gas_t *s)
{
    sda_out(s); gpio_set_level(s->sda, 0); gpio_set_level(s->scl, 1);
    i2c_delay(); gpio_set_level(s->sda, 1); i2c_delay();
}

static int i2c_write_byte(mems_gas_t *s, uint8_t byte)
{
    sda_out(s);
    for (int i = 7; i >= 0; i--) {
        gpio_set_level(s->sda, (byte >> i) & 1);
        esp_rom_delay_us(2); gpio_set_level(s->scl, 1);
        i2c_delay(); gpio_set_level(s->scl, 0);
    }
    /* Release SDA before reading ACK (same bug as old as6221 driver) */
    gpio_set_level(s->sda, 1);
    esp_rom_delay_us(5);
    sda_in(s); gpio_set_level(s->scl, 1);
    i2c_delay(); int ack = gpio_get_level(s->sda);
    esp_rom_delay_us(2); gpio_set_level(s->scl, 0);
    return ack; /* 0 = ACK, 1 = NACK */
}

static uint8_t i2c_read_byte(mems_gas_t *s, int ack)
{
    sda_in(s); uint8_t b = 0;
    for (int i = 7; i >= 0; i--) {
        gpio_set_level(s->scl, 1); i2c_delay();
        if (gpio_get_level(s->sda)) b |= (1 << i);
        gpio_set_level(s->scl, 0); esp_rom_delay_us(2);
    }
    sda_out(s); gpio_set_level(s->sda, ack ? 0 : 1);
    esp_rom_delay_us(2); gpio_set_level(s->scl, 1);
    i2c_delay(); gpio_set_level(s->scl, 0); esp_rom_delay_us(2);
    return b;
}

/* ── Standard I2C register read (LibDriver approach) ─────────────── */

static int mems_gas_read_raw(mems_gas_t *sensor, uint16_t *value)
{
    /* Datasheet example code sends 0x54/0x55 as raw 8-bit address bytes.
     * This means 7-bit addr = 0x2A.  Try that first, fall back to 0x54. */
    static const uint8_t addrs_w[2] = { 0x54, (uint8_t)(0x54 << 1) };
    static const uint8_t addrs_r[2] = { 0x55, (uint8_t)((0x54 << 1) | 1) };

    for (int attempt = 0; attempt < 2; attempt++) {
        uint8_t addr_w = addrs_w[attempt];
        uint8_t addr_r = addrs_r[attempt];

        i2c_start(sensor);
        if (i2c_write_byte(sensor, addr_w) == 0) {
            if (i2c_write_byte(sensor, 0xA1) == 0) {
                i2c_start(sensor);
                if (i2c_write_byte(sensor, addr_r) == 0) {
                    uint8_t hi = i2c_read_byte(sensor, 1);
                    uint8_t lo = i2c_read_byte(sensor, 0);
                    i2c_stop(sensor);
                    *value = ((uint16_t)hi << 8) | lo;

                    if (attempt == 1)
                        ESP_LOGI(TAG, "addr=0x54 (7-bit) worked");
                    else
                        ESP_LOGI(TAG, "addr=0x2A (7-bit) worked");
                    return 0;
                }
            }
        }
        i2c_stop(sensor);
    }

    return -1;
}

/* ── Public API ──────────────────────────────────────────────────── */

esp_err_t mems_gas_init(mems_gas_t *sensor, gpio_num_t sda, gpio_num_t scl,
                         mems_gas_type_t type)
{
    sensor->sda = sda; sensor->scl = scl; sensor->type = type;
    sensor->online = false; sensor->warmed = false;
    sensor->warmup_deadline = 0; sensor->concentration = 0;

    gpio_config_t io = {
        .pin_bit_mask = (1ULL << scl), .mode = GPIO_MODE_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE, .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    io.pin_bit_mask = (1ULL << sda); io.mode = GPIO_MODE_OUTPUT_OD;
    gpio_config(&io);
    gpio_set_level(scl, 1); gpio_set_level(sda, 1);

    /* Quick probe */
    uint16_t dummy;
    if (mems_gas_read_raw(sensor, &dummy) == 0) {
        sensor->online = true;
        sensor->warmup_deadline = esp_timer_get_time() / 1000 + 30000;
        ESP_LOGI(TAG, "%s @ %d/%d: ACK! (warmup 30s)",
                 mems_gas_name(type), sda, scl);
    } else {
        ESP_LOGW(TAG, "%s @ %d/%d: no ACK - check wiring & pull-up resistors",
                 mems_gas_name(type), sda, scl);
    }
    return sensor->online ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t mems_gas_read(mems_gas_t *sensor, uint16_t *concentration)
{
    if (!sensor->online) return ESP_ERR_INVALID_STATE;
    if (!sensor->warmed) {
        if ((esp_timer_get_time() / 1000) < sensor->warmup_deadline)
            return ESP_ERR_INVALID_STATE;
        sensor->warmed = true;
        ESP_LOGI(TAG, "%s: warmup done", mems_gas_name(sensor->type));
    }
    if (mems_gas_read_raw(sensor, concentration) != 0) return ESP_ERR_TIMEOUT;
    sensor->concentration = *concentration;
    return ESP_OK;
}

esp_err_t mems_gas_zero(mems_gas_t *sensor)
{
    if (!sensor->online || !sensor->warmed) return ESP_ERR_INVALID_STATE;
    uint8_t addr_w = (uint8_t)(0x54 << 1);
    i2c_start(sensor);
    i2c_write_byte(sensor, addr_w); i2c_write_byte(sensor, 0x32);
    i2c_write_byte(sensor, 0x00); i2c_write_byte(sensor, 0x00);
    i2c_stop(sensor);
    ESP_LOGI(TAG, "%s: zero done", mems_gas_name(sensor->type));
    return ESP_OK;
}

const char *mems_gas_name(mems_gas_type_t type)
{
    switch (type) {
        case MEMS_GAS_VOC:     return "VOC";
        case MEMS_GAS_H2:      return "H2";
        case MEMS_GAS_CO:      return "CO";
        case MEMS_GAS_NH3:     return "NH3";
        case MEMS_GAS_H2S:     return "H2S";
        case MEMS_GAS_ETHANOL: return "Ethanol";
        case MEMS_GAS_PROPANE: return "Propane";
        case MEMS_GAS_FREON:   return "Freon";
        case MEMS_GAS_NO2:     return "NO2";
        default:               return "?";
    }
}

const char *mems_gas_unit(mems_gas_type_t type)
{
    (void)type;
    return "ppm";
}
