/*
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */
#include <Wire.h>

#include "AS6221.h"
//http://rtrobot.org

AS6221::AS6221()
{
}

boolean AS6221::begin(void)
{
    _i2caddr = AS6221_ADDRESS;
    Wire.begin();
    Wire.beginTransmission(_i2caddr);
    if (Wire.endTransmission() != 0)
        return false;
    return true;
}

/***************************************************************************************************************
Get Temperature
****************************************************************************************************************/
float AS6221::GetTemperature(void)
{
    uint8_t char_temp[2];
    int16_t int_temp = 0;
    float float_temp = 0.0;
    readCommand(0x00, char_temp, 2);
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
float AS6221::GetTLOW(void)
{
    uint8_t char_temp[2];
    int16_t int_temp = 0;
    float float_temp = 0.0;

    readCommand(0x02, char_temp, 2);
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
void AS6221::SetTLOW(int16_t TLow)
{
    uint8_t char_temp[2] = {0};
    char_temp[0] = ((int16_t)(TLow / 0.0078125) >> 8);
    char_temp[1] = (int16_t)(TLow / 0.0078125) & 0xff;
    writeCommand(0x02, char_temp, 2);
}

/***************************************************************************************************************
Get High temperature threshold value
****************************************************************************************************************/
float AS6221::GetTHIGH(void)
{
    uint8_t char_temp[2];
    int16_t int_temp = 0;
    float float_temp = 0.0;

    readCommand(0x03, char_temp, 2);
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
void AS6221::SetTHIGH(int16_t THigh)
{
    uint8_t char_temp[2] = {0};
    char_temp[0] = ((int16_t)(THigh / 0.0078125) >> 8);
    char_temp[1] = (uint16_t)(THigh / 0.0078125) & 0xff;
    writeCommand(0x03, char_temp, 2);
}

/***************************************************************************************************************
Get AS6221 Config
****************************************************************************************************************/
uint16_t AS6221::GetConfig(void)
{
    uint8_t char_config[2];
    readCommand(0x01, char_config, 2);
    return (uint16_t)char_config[0] << 8 | char_config[1];
}

/***************************************************************************************************************
Set AS6221 Config
****************************************************************************************************************/
void AS6221::SetConfig(uint16_t config)
{
    uint8_t char_config[2];
    char_config[0] = config >> 8;
    char_config[1] = config & 0xff;
    writeCommand(0x01, char_config, 2);
}

boolean AS6221::readCommand(uint8_t reg, uint8_t *redata, uint8_t redata_length)
{
    Wire.beginTransmission(_i2caddr);
    Wire.write(reg);
    Wire.endTransmission(false);
    delay(15);
    while (Wire.requestFrom(_i2caddr, redata_length) != redata_length)
        ;
    for (uint8_t i = 0; i < redata_length; i++)
        redata[i] = Wire.read();
    return true;
}

void AS6221::writeCommand(uint8_t reg, uint8_t *cmd, uint8_t length)
{
    Wire.beginTransmission(_i2caddr);
    Wire.write(reg);
    delay(15);
    Wire.write(cmd, length);
    Wire.endTransmission();
}
