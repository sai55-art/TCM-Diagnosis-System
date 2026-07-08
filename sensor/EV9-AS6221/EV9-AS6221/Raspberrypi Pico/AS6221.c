/*
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */
#include "AS6221.h"
#include <stdlib.h>

/***************************************************************************************************************
i2c master initialization
****************************************************************************************************************/
void rtrobot_i2c_init(void)
{
    i2c_init(i2c_default, 50 * 1000);
    gpio_set_function(PICO_DEFAULT_I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(PICO_DEFAULT_I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(PICO_DEFAULT_I2C_SDA_PIN);
    gpio_pull_up(PICO_DEFAULT_I2C_SCL_PIN);
    bi_decl(bi_2pins_with_func(PICO_DEFAULT_I2C_SDA_PIN, PICO_DEFAULT_I2C_SCL_PIN, GPIO_FUNC_I2C));
}

/***************************************************************************************************************
AS6221 Read Command
****************************************************************************************************************/
uint16_t AS6221_ReadCommand(uint8_t reg_addr, uint8_t *rev_data, size_t length)
{
    i2c_write_blocking(i2c_default, AS6221_I2CADDR, &reg_addr, 1, true);
    i2c_read_blocking(i2c_default, AS6221_I2CADDR, rev_data, length, false);
}

/***************************************************************************************************************
AS6221 Write Command
****************************************************************************************************************/
void AS6221_WriteCommand(uint8_t reg_addr, uint8_t *send_data, uint16_t length)
{
    uint8_t *reg = malloc(length + 2);
    reg[0] = reg_addr;
    for (int i = 0; i < length; i++)
        reg[i + 1] = send_data[i];
    i2c_write_blocking(i2c_default, AS6221_I2CADDR, reg, length + 1, false);
    free(reg);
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
