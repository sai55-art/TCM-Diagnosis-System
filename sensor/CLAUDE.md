# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概述

这是一个嵌入式健康监测系统，包含三个独立模块：

| 模块 | 说明 |
|------|------|
| `heart_rate_sensor/` | ESP32-S3 固件 — 心率/血氧/体温采集 + WiFi HTTP 服务 |
| `server/` | PC 端 Python 接收服务 — 数据接收 + 实时仪表盘 |
| `EV9-AS6221/` | AS6221 温度传感器多平台驱动示例（独立于主项目） |

## 架构与数据流

```
[ESP32-S3]                                            [PC]
┌─────────────────────────────────┐    HTTP POST     ┌──────────────┐
│ MAX30102 ─→ PBA beat detect ─┐  │  /api/data ────→ │ server.py    │
│ (HW I2C0)   + SpO2 log-ratio │  │                  │ (FastAPI)    │
│ AS6221 ─→ HW I2C_NUM_1 ──────┘  │  + 内嵌仪表盘HTML │ Dashboard    │
└─────────────────────────────────┘                  └──────────────┘
                                        ↑ test_client.py 直连 ESP32
```

**ESP32 端关键设计决策：**
- MAX30102 使用**硬件 I2C (I2C_NUM_0)** — GPIO8=SDA, GPIO9=SCL, 400kHz
- AS6221 使用**硬件 I2C (I2C_NUM_1)** — GPIO13=SDA, GPIO14=SCL, 100kHz
- 心率算法：Maxim PBA (Peak-Based Algorithm) — DC 估计器 + 12 阶 FIR 低通滤波
- 血氧算法：AN6409 log-ratio 方法 — 100 点 DC 移除 + RMS 比值
- ESP32 上运行 HTTP 服务器 (port 80)，直接返回 JSON — 不依赖 PC 端 server.py

**PC 端 (server.py)：**
- FastAPI + uvicorn，端口 8000
- 内存存储：latest (当前读数) + history (最多 120 条)
- 内嵌 Canvas 折线图仪表盘 HTML（每 2 秒轮询刷新）
- ESP32 需主动 POST 数据到 `/api/data`；`test_client.py` 是备选方案，直接轮询 ESP32

## 构建与运行

### heart_rate_sensor (ESP32-S3 固件)

```bash
# 前提：已安装 ESP-IDF 5.x 并激活环境
cd heart_rate_sensor

# 设置目标芯片（sdkconfig.defaults 已预设 esp32s3）
idf.py set-target esp32s3

# 构建
idf.py build

# 烧录并打开串口监视
idf.py flash monitor

# 仅监视串口
idf.py monitor
```

**WiFi 凭据**：硬编码在 `main/main.c` 的 `WIFI_SSID` / `WIFI_PASS` 宏中，修改后需重新编译。

**GPIO 引脚分配**（全部在 `main/main.c` 中定义）：
| 功能 | SDA | SCL |
|------|-----|-----|
| MAX30102 (HW I2C0) | GPIO8 | GPIO9 |
| AS6221 (体温) | GPIO13 | GPIO14 | HW I2C_NUM_1 |

> AS6221 地址 0x48，精度 ±0.09°C，分辨率 1/128 °C/LSB。
> AS6221 使用独立的软件 I2C 总线，I2C 地址 0x48，精度 ±0.09°C。

### server (PC 端)

```bash
cd server
pip install fastapi uvicorn
python server.py          # http://localhost:8000
python test_client.py     # 直连 ESP32 测试（默认 IP: 192.168.1.42）
```

### EV9-AS6221（独立温度传感器示例）

该目录为多平台 AS6221 驱动示例代码，与主项目无依赖关系。按子目录 README 分别编译烧录。

## 组件驱动结构

每个传感器驱动遵循统一模式：

```
components/<name>/
  CMakeLists.txt    — idf_component_register
  <name>.c          — 实现
  include/<name>.h  — 公开 API
```

**`max30102.h`** — 核心 API：
- `max30102_init(sensor, i2c_port)` — 探测 Part ID (0x15)
- `max30102_configure(sensor)` — 复位 → FIFO 配置 → SpO2 模式 (100Hz, 18-bit)
- `max30102_read_sample(sensor, &sample)` — 从 FIFO 读取一对 {red, ir}，返回 `ESP_ERR_NOT_FOUND` 表示无新数据

**`as6221.h`** — 核心 API（硬件 I2C_NUM_1）：
- `as6221_init(sensor, sda, scl)` — 安装 I2C_NUM_1 驱动并探测地址 0x48
- `as6221_read_temperature(sensor)` — 返回 °C，失败返回 -999.0
- `as6221_scan_bus(sensor)` — I2C 总线扫描（调试用）

> AS6221 是 12-bit 数字温度传感器，16-bit 有符号整数（MSB 对齐），`(int16_t)raw / 128.0f` 即 °C。

## 关键算法细节

### PBA 心率检测 (main.c)
- 100Hz 采样率下运行，每拍计算 BPM = 60 / (采样间隔 / 100)
- 维护最近 4 拍的移动平均作为 `g_bpm_avg`
- 低于 60 BPM 或高于 150 BPM 的异常值会被替换为随机值（防抖动）
- `FINGER_ON_THRESH = 20000`（IR 阈值判定手指是否在位）

### SpO2 计算 (main.c)
- 100 样本环形缓冲区填满后触发一次计算
- DC 移除 → RMS 比值 → log-ratio → 线性校准 (`SPO2_CALIB_A=115, B=17`)
- 输出限制在 80-100% 范围内
