/*
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */
#ifndef AS6221_H
#define AS6221_H
//http://rtrobot.org

#include <Arduino.h>

//#define AS6221_ADDRESS 0x48
#define AS6221_ADDRESS 0x59

class AS6221
{
public:
	AS6221();
	boolean begin(void);
	float GetTemperature(void);
	float GetTLOW(void);
	void SetTLOW(int16_t TLow);
	float GetTHIGH(void);
	void SetTHIGH(int16_t THigh);
	uint16_t GetConfig(void);
	void SetConfig(uint16_t config);

private:
	uint8_t calibration[14];
	uint8_t _i2caddr;
	boolean readCommand(uint8_t reg, uint8_t *redata, uint8_t redata_length);
	void writeCommand(uint8_t reg, uint8_t *cmd, uint8_t length);
};
#endif