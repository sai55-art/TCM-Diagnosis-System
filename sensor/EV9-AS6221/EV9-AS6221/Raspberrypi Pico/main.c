/**
 * Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/binary_info.h"
#include "AS6221.h"

int main()
{
    stdio_init_all();

    sleep_ms(10000);
    printf("boot......\r\n");
    AS6221_Init();

    while (true)
    {
        float temperature = 0.0;
		temperature = AS6221_GetTemperature();
		printf("%2f\r\n", temperature);
        sleep_ms(100);
    }
    return 0;
}
