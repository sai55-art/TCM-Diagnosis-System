/*
 * main.c:
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 * use keil5.
 */
#include "delay.h"
#include "uart.h"
#include "i2c.h"
#include "AS6221.h"
#include <stdio.h>
void main(void)
{
	Uart_Init();
	Delay_Ms(1000);
	printf("Start.\r\n");

	while (1)
	{
        float temperature = 0.0;
        temperature = AS6221_GetTemperature();
        printf("%2f\r\n", temperature);
		Delay_Ms(1000);
	}
}
