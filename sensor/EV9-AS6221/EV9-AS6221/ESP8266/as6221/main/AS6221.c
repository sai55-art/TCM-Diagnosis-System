/*
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */
#include "AS6221.h"
#include <driver/i2c.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"

#define ESP_MASTER_ADDR AS6221_I2CADDR
#define I2C_MASTER_SDA_IO (gpio_num_t)14
#define I2C_MASTER_SCL_IO (gpio_num_t)12
#define I2C_MASTER_FREQ_HZ 50000

/***************************************************************************************************************
i2c master initialization
****************************************************************************************************************/
esp_err_t rtrobot_i2c_init(void)
{
    i2c_config_t conf;
    conf.mode = I2C_MODE_MASTER;
    conf.sda_io_num = I2C_MASTER_SDA_IO;
    conf.sda_pullup_en = 1;
    conf.scl_io_num = I2C_MASTER_SCL_IO;
    conf.scl_pullup_en = 1;
    conf.clk_stretch_tick = 300;
    i2c_driver_install(I2C_NUM_0, conf.mode);
    return i2c_param_config(I2C_NUM_0, &conf);
}

/***************************************************************************************************************
AS6221 Read Command
****************************************************************************************************************/
uint16_t AS6221_ReadCommand(uint8_t reg, uint8_t *data_rd, size_t length)
{
    if (length == 0)
        return true;
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (ESP_MASTER_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write_byte(cmd, reg, true);

    vTaskDelay(15 / portTICK_PERIOD_MS);
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (ESP_MASTER_ADDR << 1) | I2C_MASTER_READ, true);
    if (length > 1)
        i2c_master_read(cmd, data_rd, length - 1, (i2c_ack_type_t)0x0);
    i2c_master_read_byte(cmd, data_rd + length - 1, (i2c_ack_type_t)0x01);
    i2c_master_stop(cmd);
    esp_err_t err = i2c_master_cmd_begin(I2C_NUM_0, cmd, 200 / portTICK_RATE_MS);
    i2c_cmd_link_delete(cmd);
    return err;
}

/***************************************************************************************************************
AS6221 Write Command
****************************************************************************************************************/
esp_err_t AS6221_WriteCommand(uint8_t reg_addr, uint8_t *reg_data, uint16_t length)
{
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (ESP_MASTER_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write_byte(cmd, reg_addr, true);
    i2c_master_write(cmd, reg_data, length, true);

    i2c_master_stop(cmd);
    esp_err_t ret = i2c_master_cmd_begin(I2C_NUM_0, cmd, 200 / portTICK_RATE_MS);
    i2c_cmd_link_delete(cmd);
    return ret;
}

/***************************************************************************************************************
Get Temperature
****************************************************************************************************************/
float AS6221_GetTemperature(void)
{
    uint8_t char_temp[2];
    int16_t int_temp = 0;
    float float_temp = 0.0;
    AS6221_ReadCommand(0x00, char_temp, 2);
    int_temp = char_temp[0] << 8 | char_temp[1];
    if (int_temp < 32767)
        float_temp = (float)int_temp * 0.0078125;

    if (int_temp >= 32767)
        float_temp = (float)((int_temp - 1) * 0.0078125) * -1;
    return float_temp;
}

/***************************************************************************************************************
Get Low temperature threshold value
****************************************************************************************************************/
float AS6221_GetTLOW(void)
{
    uint8_t char_temp[2];
    int16_t int_temp = 0;
    float float_temp = 0.0;

    AS6221_ReadCommand(0x02, char_temp, 2);
    int_temp = char_temp[0] << 8 | char_temp[1];

    if (int_temp < 32767)
        float_temp = (float)int_temp * 0.0078125;

    if (int_temp >= 32767)
        float_temp = (float)((int_temp - 1) * 0.0078125) * -1;

    return float_temp;
}

/***************************************************************************************************************
Set Low temperature threshold value
****************************************************************************************************************/
void AS6221_SetTLOW(int16_t TLow)
{
    uint8_t char_temp[2] = {0};
    char_temp[0] = ((int16_t)(TLow / 0.0078125) >> 8);
    char_temp[1] = (int16_t)(TLow / 0.0078125) & 0xff;
    AS6221_WriteCommand(0x02, char_temp, 2);
}

/***************************************************************************************************************
Get High temperature threshold value
****************************************************************************************************************/
float AS6221_GetTHIGH(void)
{
    uint8_t char_temp[2];
    int16_t int_temp = 0;
    float float_temp = 0.0;

    AS6221_ReadCommand(0x03, char_temp, 2);
    int_temp = char_temp[0] << 8 | char_temp[1];

    if (int_temp < 32767)
        float_temp = (float)int_temp * 0.0078125;

    if (int_temp >= 32767)
        float_temp = (float)((int_temp - 1) * 0.0078125) * -1;

    return float_temp;
}

/***************************************************************************************************************
Set High temperature threshold value
****************************************************************************************************************/
void AS6221_SetTHIGH(int16_t THigh)
{
    uint8_t char_temp[2] = {0};
    char_temp[0] = ((int16_t)(THigh / 0.0078125) >> 8);
    char_temp[1] = (uint16_t)(THigh / 0.0078125) & 0xff;
    AS6221_WriteCommand(0x03, char_temp, 2);
}

/***************************************************************************************************************
Get AS6221 Config
****************************************************************************************************************/
uint16_t AS6221_GetConfig(void)
{
    uint8_t char_config[2];
    AS6221_ReadCommand(0x01, char_config, 2);
    return (uint16_t)char_config[0] << 8 | char_config[1];
}

/***************************************************************************************************************
Set AS6221 Config
****************************************************************************************************************/
void AS6221_SetConfig(uint16_t config)
{
    uint8_t char_config[2];
    char_config[0] = config >> 8;
    char_config[1] = config & 0xff;
    AS6221_WriteCommand(0x01, char_config, 2);
}

/***************************************************************************************************************
AS6221 Init
****************************************************************************************************************/
void AS6221_Init(void)
{
    rtrobot_i2c_init();
}
