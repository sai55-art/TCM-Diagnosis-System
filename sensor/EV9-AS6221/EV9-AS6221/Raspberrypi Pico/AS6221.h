/*
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */
#ifndef _AS6221_H_
#define _AS6221_H_

#include "hardware/i2c.h"
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "pico/binary_info.h"


#define AS6221_I2CADDR (0x48)


void AS6221_Init(void);
float AS6221_GetTemperature(void);
float AS6221_GetTLOW(void);
void AS6221_SetTLOW(int16_t TLow);
float AS6221_GetTHIGH(void);
void AS6221_SetTHIGH(int16_t THigh);
uint16_t AS6221_GetConfig(void);
void AS6221_SetConfig(uint16_t config);

#endif /* _AS6221_H_ */
