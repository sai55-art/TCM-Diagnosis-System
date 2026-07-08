/* Copyright 2018 Canaan Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include <bsp.h>
#include <sysctl.h>
#include <syslog.h>
#include <plic.h>
#include "AS6221.h"

int main(void)
{
	sysctl_pll_set_freq(SYSCTL_PLL0, 800000000UL);

	msleep(100);
	AS6221_Init();

	while (1)
	{
		float temperature = 0.0;
		temperature = AS6221_GetTemperature();
		printf("%2f\r\n", temperature);
		msleep(100);
	}
	return 0;
}


