#!/usr/bin/env python3

# RTrobot AS6221 Test
# http://rtrobot.org

import time
import fcntl
import array
import numpy as np
import RPi.GPIO as GPIO
import numpy as np

I2C_SLAVE = 0x0703


class RTrobot_AS6221:
    AS6221_ADDRESS = (0x48)

    def __init__(self, i2c_no=1, i2c_addr=AS6221_ADDRESS):
        global AS6221_rb, AS6221_wb
        global calibration
        AS6221_rb = open("/dev/i2c-"+str(i2c_no), "rb", buffering=0)
        AS6221_wb = open("/dev/i2c-"+str(i2c_no), "wb", buffering=0)
        print("Thanks for using RTrobot module")
        fcntl.ioctl(AS6221_rb, I2C_SLAVE, i2c_addr)
        fcntl.ioctl(AS6221_wb, I2C_SLAVE, i2c_addr)

    # AS6221 Get Temperature
    def AS6221_GetTemperature(self):
        reg_data = [0x00]
        float_temp = 0
        rev_data = self.AS6221_i2c_read(reg_data, 2)
        int_temp = rev_data[0] << 8 | rev_data[1]
        if int_temp < 32767:
            float_temp = int_temp * 0.0078125

        if int_temp >= 32767:
            float_temp = ((int_temp - 1) * 0.0078125) * -1
        return float_temp

    # Get Low temperature threshold value
    def AS6221_GetTLOW(self):
        reg_data = [0x02]
        float_temp = 0
        rev_data = self.AS6221_i2c_read(reg_data, 2)
        int_temp = rev_data[0] << 8 | rev_data[1]
        if int_temp < 32767:
            float_temp = int_temp * 0.0078125

        if int_temp >= 32767:
            float_temp = ((int_temp - 1) * 0.0078125) * -1
        return float_temp

    # Set Low temperature threshold value
    def AS6221_SetTLOW(self, TLow):
        reg_data = [0x02, 0x00, 0x00]
        reg_data[1] = int(TLow / 0.0078125) >> 8
        reg_data[2] = int(TLow / 0.0078125) & 0xff
        self.AS6221_i2c_write(reg_data)

    # Get Low temperature threshold value
    def AS6221_GetTHIGH(self):
        reg_data = [0x03]
        float_temp = 0
        rev_data = self.AS6221_i2c_read(reg_data, 2)
        int_temp = rev_data[0] << 8 | rev_data[1]
        if int_temp < 32767:
            float_temp = int_temp * 0.0078125

        if int_temp >= 32767:
            float_temp = ((int_temp - 1) * 0.0078125) * -1
        print(float_temp)
        return float_temp

    # Set Low temperature threshold value
    def AS6221_SetTLOW(self, TLow):
        reg_data = [0x03, 0x00, 0x00]
        reg_data[1] = int(TLow / 0.0078125) >> 8
        reg_data[2] = int(TLow / 0.0078125) & 0xff
        self.AS6221_i2c_write(reg_data)

    # Get AS6221 Config
    def AS6221_GetConfig(self):
        reg_data = [0x01]
        rev_data = self.AS6221_i2c_read(reg_data, 2)
        return rev_data

    # Set AS6221 Config
    def AS6221_SetConfig(self, config):
        reg_data = [0x01, config >> 8, config & 0xff]
        self.AS6221_i2c_write(reg_data)

    ######################################i2C######################################

    def AS6221_i2c_read(self, reg, length, delays=0.015):
        self.AS6221_i2c_write(reg)
        time.sleep(delays)
        tmp = AS6221_rb.read(length)
        data = array.array('B', tmp)
        return data

    def AS6221_i2c_write(self, reg):
        buf_binary = bytearray(reg)
        AS6221_wb.write(buf_binary)
