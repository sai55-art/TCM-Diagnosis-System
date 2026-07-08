# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概述

亚博智能 (Yahboom) ESP32-S3 AI 开发板固件项目，基于 **ESP-IDF v5.1.2**。实现 WiFi 摄像头图传、AI 视觉检测、串口/I2C 通信等功能。

- **芯片**: ESP32-S3
- **摄像头传感器**: GC2145 (默认，`XCLK_FREQ_HZ=15MHz`)
- **WiFi 模式**: AP+STA 共存 (`WIFI_MODE_APSTA`)
  - AP: SSID `Yahboom_ESP32_WIFI`, IP `192.168.4.1`
  - STA: 连接外部路由器
- **分区表**: 自定义 `partitions.csv`（factory 3.8M + nvs 16K + fr 128K）
- **固件版本**: AI_V1.5.1

## 构建与烧录

### 环境要求

ESP-IDF v5.1.2 须已安装，`IDF_PATH` 环境变量已设置。项目通过 `CMakeLists.txt` 顶层的 `include($ENV{IDF_PATH}/tools/cmake/project.cmake)` 引用 ESP-IDF 构建系统。

### 构建命令

```bash
# 设置目标芯片（首次或更换芯片时）
idf.py set-target esp32s3

# 编译
idf.py build

# 烧录（替换 PORT 为实际串口号）
idf.py -p PORT flash

# 串口监视
idf.py -p PORT monitor

# 一步完成：编译 + 烧录 + 监视
idf.py -p PORT build flash monitor
```

### 配置

```bash
# 打开 menuconfig 图形化配置
idf.py menuconfig
```

关键配置文件：
- `sdkconfig.defaults` — 基础默认配置
- `sdkconfig.defaults.esp32s3` — ESP32-S3 专属覆盖（Yahboom 摄像头 pin 映射、PSRAM 配置）
- `sdkconfig` — 当前激活的完整配置（自动生成，不应手动编辑）

## 代码架构

```
CMakeLists.txt                  # 项目级 CMake，项目名 Camera_Display
main/
├── CMakeLists.txt              # 注册 src/ ai/ include/ 三个目录
├── app_main.cpp                # 入口 app_main()，统一初始化和模块串联
├── include/                    # 公共头文件
│   ├── yahboom_camera.h        # 摄像头 pin 定义（多板适配）+ my_register_camera() 声明
│   ├── app_mywifi.h            # WiFi 初始化
│   ├── app_myhttpd.hpp         # HTTP 服务器（图传 + 控制 API）
│   ├── app_mymdns.h            # mDNS 服务发现
│   ├── app_myperipherals.h     # 外设解码（二维码/条形码扫描）
│   ├── esp_code_scanner.h      # 二维码/条形码扫描引擎接口
│   ├── my_usart.h              # UART0（GPIO43/44）+ AI 模式枚举、人脸识别状态枚举
│   ├── my_usart1_user.h        # UART1（GPIO36/35）
│   ├── my_user_iic.h           # I2C 从机（地址 0x33）+ 寄存器定义 + IIC_REG_Data 结构体
│   └── mykey.h                 # BOOT0 按键（GPIO0）驱动
├── src/                        # 模块实现
│   ├── yahboom_camera.c        # 摄像头初始化 + FreeRTOS 采集任务
│   ├── app_mywifi.c            # WiFi AP+STA 初始化与事件处理
│   ├── app_myhttpd.cpp         # HTTP 服务器：stream/capture/control/status/mdns 等端点
│   ├── app_mymdns.c            # mDNS 服务注册 + 定时查询其他摄像头
│   ├── app_myperipherals.c     # 二维码/条形码解码任务
│   ├── my_usart.c              # UART0 收发任务 + 串口命令解析
│   ├── my_usart1_user.c        # UART1 收发任务
│   ├── my_user_iic.c           # I2C 从机通信任务 + 寄存器读写
│   └── mykey.c                 # 按键任务：短按/长按/双击检测
└── ai/                         # AI 工具
    ├── yahboom_ai_utils.hpp    # 检测结果绘制、解码 API
    └── yahboom_ai_utils.cpp    # 检测框绘制（RGB565/RGB888）+ UART/I2C 结果输出
```

## 核心模块数据流

### 摄像头采集 → 图传

```
esp_camera_fb_get()          # task_process_handler (Core 1)
    ↓ xQueueFrameI
HTTP stream_handler          # MJPEG 流，端口 81
HTTP capture_handler         # 单帧 JPEG 抓拍，端口 80
```

- 摄像头初始化在 `my_register_camera()` 中完成，帧缓冲存于 PSRAM
- `xQueueFrameI` 为 FreeRTOS 队列，传递 `camera_fb_t*`
- HTTP 服务器在**两个端口**上运行：
  - 端口 80: 控制 API（`/control`, `/status`, `/capture`, `/` 等）
  - 端口 81: MJPEG 视频流（`/stream`）

### AI 检测链（需额外启用）

```
摄像头帧 → app_myperipherals.c (二维码扫描)
         → 人脸检测 / 猫狗检测 / 颜色识别 等（需主控芯片配合）
         → 结果通过 UART0/UART1/I2C 三路输出
```

### I2C 从机通信

ESP32-S3 作为 **I2C 从机**（地址 `0x33`），接收主机指令控制摄像头翻转、系统复位，同时将 AI 检测结果（坐标、ID、面积）通过 I2C 寄存器提供给主机读取。

### 按键输入

BOOT0 按键（GPIO0）支持三种操作：
- **短按**: 循环发送 key flag（1→2→3→4）
- **双击**: flag 减 1
- **长按**: flag 加 1

## 关键设计注意事项

### 摄像头

- 当前采用 `CONFIG_CAMERA_MODULE_ESP_S3_YAHBOOM`，pin 定义与 ESP-S3-EYE 不同（D0-D4 排列差异，PWDN/RESET 有实际引脚）
- `XCLK_FREQ_HZ` 硬编码为 15MHz（GC2145 传感器限制，不能调高）
- 帧缓冲存储在 PSRAM（`CAMERA_FB_IN_PSRAM`）
- GC2145 传感器初始化时关闭了白平衡（`reg 0x42 → 0xfd`）

### WiFi

- WiFi 配置（SSID/密码）**硬编码**在 `app_mywifi.c` 顶部变量中，不依赖 menuconfig
- 同时启动 AP 和 STA，等待 STA 连接成功后才继续
- STA IP 通过全局数组 `sta_ip_connect[4]` 共享给其他模块

### 内存

- ESP32-S3 PSRAM 启用（Quad 模式 80MHz），使用 `SPIRAM_USE_MALLOC` 模式
- 内部保留 32KB（`SPIRAM_MALLOC_RESERVE_INTERNAL=32768`）
- 堆栈允许分配在外部内存

### HTTP 服务器

- 内嵌多个 gzip 压缩的 HTML 页面（通过 `EMBED_FILES` 在构建时嵌入二进制）
- 根据摄像头 PID（OV2640/OV3660/OV5640/GC2145）返回不同的 index 页面
- 支持 CORS（所有端点返回 `Access-Control-Allow-Origin: *`）

### 串口

- **UART0** (GPIO 43/44, 115200): 主通信口，用于固件版本打印、IP 查询、AI 结果输出
- **UART1** (GPIO 36/35, 115200): 扩展通信口，同步输出 AI 结果

### 分区表

自定义 3 分区：`factory`(3.8M) + `nvs`(16K) + `fr`(128K)。`fr` 分区为人脸识别数据存储区。

## QEMU 仿真

支持 QEMU 仿真（如 `.vscode/launch.json` 中的 Debug 配置）。仿真时：
- 使用 `idf.py build` 而非 cmake 直调
- 仿真路径见 `.vscode/launch.json` 中的 `cwd` 和 `program` 字段
