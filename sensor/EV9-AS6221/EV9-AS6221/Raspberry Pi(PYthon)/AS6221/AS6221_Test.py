#!/usr/bin/env python3

# RTrobot AS6221 Sensor Test
# http://rtrobot.org

import RTrobot_AS6221
import sys
import time
import RPi.GPIO as GPIO

as62xx = RTrobot_AS6221.RTrobot_AS6221()

try:
    while True:
        temperature = as62xx.AS6221_GetTemperature()
        print(str(temperature))
        time.sleep(0.1)

except KeyboardInterrupt:
    pass
GPIO.cleanup()
