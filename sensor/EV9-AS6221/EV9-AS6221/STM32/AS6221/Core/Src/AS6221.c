/*
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */
#include "AS6221.h"
#include "main.h"

extern I2C_HandleTypeDef hi2c1;

/***************************************************************************************************************
AS6221 Read Command
****************************************************************************************************************/
void AS6221_ReadCommand(uint8_t reg_addr, uint8_t *rev_data, uint8_t length)
{
    HAL_I2C_Mem_Read(&hi2c1, AS6221_I2CADDR << 0x01, reg_addr, 1, rev_data, length, 100);
}

/***************************************************************************************************************
AS6221 Write Command
****************************************************************************************************************/
void AS6221_WriteCommand(uint8_t reg_addr, uint8_t *send_data, uint16_t len)
{
    HAL_I2C_Mem_Write(&hi2c1, AS6221_I2CADDR << 0x01, reg_addr, 1, send_data, len, 100);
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
bool AS6221_Init(void)
{
    if (HAL_OK == HAL_I2C_IsDeviceReady(&hi2c1, AS6221_I2CADDR << 1, 3u, 10u))
        return true;
    else
        return false;
}
