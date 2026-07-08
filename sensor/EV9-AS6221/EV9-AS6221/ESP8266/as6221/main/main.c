/*
 * main.c:
 * Copyright (c) 2014-2020 Rtrobot. <admin@rtrobot.org>
 *  <http://rtrobot.org>
 ***********************************************************************
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "AS6221.h"

void i2c_AS6221_task(void *pvParameters)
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
    ESP_ERROR_CHECK( nvs_flash_init() );
    xTaskCreate(i2c_AS6221_task, "i2c_as6221_task", 4096 *2, NULL, 2, NULL);
}
