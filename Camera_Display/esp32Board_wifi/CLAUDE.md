# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概述

基于 ESP-IDF 的 ESP32-S3 摄像头图传开发板固件（Yahboom/亚博智能）。运行在 AP+STA 双模 WiFi 下，提供摄像头视频流、HTTP API 控制和 mDNS 服务发现。

- **板子型号**: ESP-S3-YAHBOOM (或 ESP-S3-EYE)，摄像头传感器 GC2145
- **固件版本**: AI_V1.5.1
- **框架**: ESP-IDF (v5.x)，使用 CMake 构建系统
- **芯片**: ESP32-S3

## 构建与烧录

```bash
idf.py build          # 编译
idf.py -p COMx flash  # 烧录
idf.py monitor        # 串口监视器 (115200)
```

## WiFi 配置

WiFi 凭据在 `main/src/app_mywifi.c` 中硬编码:

| 模式 | SSID | 密码 | IP |
|------|------|------|-----|
| STA | `创云实验室1` | `Aa123456` | DHCP 获取 |
| AP | `Yahboom_ESP32_WIFI` | 无密码 | `192.168.4.1` |

## 架构

```
app_main.cpp                    # 入口: UART1 → WiFi → 摄像头 → mDNS → HTTPD → UART0
├── app_mywifi.c               # WiFi AP+STA 双模初始化
├── yahboom_camera.c           # GC2145 摄像头驱动
├── app_myhttpd.cpp            # HTTP: 端口80(API/控制页), 端口81(MJPEG流)
├── app_mymdns.c               # mDNS: _esp-cam._tcp 服务广播
├── my_usart.c / my_usart1_user.c  # 串口通信
├── my_user_iic.c              # I2C 从机
└── mykey.c                    # 按键输入
```

## HTTP API

| 路径 | 方法 | 功能 |
|------|------|------|
| `/` | GET | 摄像头控制网页 |
| `/capture` | GET | 单帧 JPEG |
| `/stream` | GET | MJPEG 视频流 (端口81) |
| `/status` | GET | 摄像头状态 JSON |
| `/control` | GET | 控制参数 (`?var=quality&val=10`) |
| `/mdns` | GET | mDNS 查询 JSON |

## 关键注意事项

- 摄像头 PIXFORMAT_RGB565 + FRAMESIZE_QVGA (320x240), XCLK=15MHz
- gReturnFB=true 防止帧缓冲内存泄漏
- SSID 缓冲区 20 字节，中文 UTF-8 注意不超过 19 字节
