/*
 * main.c:
 * Copyright (c) 2014-2021 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */

#include <stdio.h>
#include <nvs_flash.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "AS6221.h"

void i2c_as6221_task(void *pvParameters)
{
	AS6221_Init();
	while (1)
	{
		float temperature = 0.0;
		temperature = AS6221_GetTemperature();
		printf("%2f\r\n", temperature);
		vTaskDelay(100 / portTICK_PERIOD_MS);
	}
}

void app_main()
{
	nvs_flash_init();
	xTaskCreate(i2c_as6221_task, "i2c_as6221_task", 4096, NULL, 5, NULL);
}
