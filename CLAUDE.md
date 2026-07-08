# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概述

这是一个**中医四诊仪综合健康诊断系统**，由四个硬件/软件模块组成一个完整的数据采集→分析→AI 交互链路。

## 系统架构与数据流

```
┌─────────────────────────────────────────────────────────────────────┐
│                          四诊仪 完整系统                              │
│                                                                     │
│  ┌──────────────────────┐     HTTP POST     ┌──────────────────────┐│
│  │ 传感器模块 (ESP32-S3) │ ────────────────→ │   服务器 (zda 云端)   ││
│  │                      │  /api/v1/public/  │                      ││
│  │ MAX30102 心率/血氧    │   health-data     │ smart-band-platform  ││
│  │ AS6221   体温         │                   │ FastAPI + SQLite     ││
│  │ MQ-2/135 气体(闻诊)   │                   │ 112.126.56.110:8000  ││
│  └──────────────────────┘                   └──────────┬───────────┘│
│                                                         │           │
│  ┌──────────────────────┐                              │ HTTP GET   │
│  │ 摄像头模块 (ESP32-S3) │                              ▼           │
│  │ GC2145 望诊(面诊/舌诊)│                   ┌──────────────────────┐│
│  │ AI 人脸/颜色检测      │                   │ AI 聊天机器人 (百炼)   ││
│  │ MJPEG 视频流          │                   │ 阿里云百炼 多模态套件  ││
│  └──────────────────────┘                   │ 自定义插件调用服务器API ││
│                                              │ → 通义千问生成自然语言  ││
│                                              │ → 回复用户健康分析     ││
│                                              └──────────────────────┘│
└─────────────────────────────────────────────────────────────────────┘
```

### 四个核心模块

| 模块 | 硬件 | 角色 | 中医四诊对应 |
|------|------|------|-------------|
| **传感器模块** (`sensor/`) | ESP32-S3 + MAX30102 + AS6221 + MQ气体 | 采集心率/血氧/体温/气体 → 上传服务器 | **切诊**(脉诊) + **闻诊**(嗅诊) |
| **摄像头模块** (`Camera_Display/` `esp32Board_wifi/`) | ESP32-S3 + GC2145 | AI 视觉检测(人脸/颜色) + 视频图传 | **望诊**(面诊/舌诊) |
| **服务器** (`smart-band-platform/`) | Python 后端 (zda 云服务器) | 数据中心：存储、统计、AI 报告生成 | 数据中枢 |
| **AI 聊天机器人** | 阿里云百炼 (Bailian) | 自定义插件调用服务器 API → 通义千问总结 → 回复用户 | **问诊**(交互) |

### 数据流（完整链路）

```
1. 用户佩戴传感器 → ESP32-S3 采集生理数据
2. ESP32 → HTTP POST → 服务器 112.126.56.110:8000/api/v1/public/health-data
3. 数据存入 SQLite/MySQL 数据库
4. 用户与 AI 百炼聊天机器人对话（如：「我现在心率多少？」）
5. 百炼自定义插件 → HTTP GET → 服务器 public API → 获取健康数据
6. 通义千问大模型 → 自然语言总结 → 回复用户
```

## 各模块详细说明

### 1. 传感器模块 (`sensor/`) → 详见 `sensor/CLAUDE.md`

**ESP32-S3 固件** (`heart_rate_sensor/`)：
- MAX30102：硬件 I2C_NUM_0 (GPIO8/9, 400kHz)，PBA 心率算法 + AN6409 血氧算法
- AS6221：硬件 I2C_NUM_1 (GPIO13/14, 100kHz)，±0.09°C 体温
- MQ-2/MQ-135：ADC 气体传感器（闻诊）
- ESP32 自身运行 HTTP 服务器 (port 80) 供本地调试
- **同时向云端服务器 POST 数据**（地址硬编码在 `main.c`）：
  ```c
  #define SERVER_URL "http://112.126.56.110:8000/api/v1/public/health-data"
  #define API_KEY    "smart-band-public-key-2024"
  #define DEVICE_SN  "SN-2024-001"
  ```

**PC 本地接收端** (`server/`)：
```bash
cd sensor/server
pip install fastapi uvicorn
python server.py          # http://localhost:8000 (实时仪表盘)
python test_client.py     # 直连 ESP32 调试 (默认 IP: 192.168.1.42)
```

**构建**：
```bash
cd sensor/heart_rate_sensor
idf.py set-target esp32s3
idf.py build flash monitor
```

### 2. 摄像头模块 (`Camera_Display/` 和 `esp32Board_wifi/`) → 详见各子目录 CLAUDE.md

亚博智能 ESP32-S3 AI 开发板，用于**望诊**（面诊/舌诊图像采集）。

- WiFi AP+STA 双模，摄像头 GC2145
- HTTP：端口 80 (控制 API) + 端口 81 (MJPEG 视频流)
- AI 能力：人脸检测、猫狗检测、颜色识别、二维码扫描
- I2C 从机 (地址 0x33)：接受外部 MCU 指令控制摄像头翻转、系统复位
- UART0 (GPIO43/44) + UART1 (GPIO35/36)：AI 检测结果输出

两个版本的区别：
- `Camera_Display/esp32Board_wifi/`：WiFi 凭据**硬编码**在 `app_mywifi.c`
- `esp32Board_wifi/`：增加 **WiFi 配网**功能，凭据存储在 NVS，首次启动进入配网模式

```bash
cd Camera_Display  # 或 esp32Board_wifi
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

### 3. 服务器 (`smart-band-platform/`) — 数据中枢

部署在 **zda 云服务器** `112.126.56.110`，是整个系统的数据中心。

**后端架构** (`backend/app/`)：
```
app/
├── main.py              # FastAPI 入口 + lifespan (启动时 init_db + ESP32 轮询)
├── database.py          # SQLAlchemy 引擎 + 手动 ALTER TABLE 迁移
├── esp32_poller.py      # 后台线程：轮询 ESP32 (192.168.1.42) → 写入 DB
├── api/v1/
│   ├── auth.py          # 用户注册/登录 (JWT)
│   ├── users.py         # 用户管理
│   ├── devices.py       # 设备绑定管理
│   ├── health_data.py   # 健康数据查询 + 统计
│   ├── reports.py       # AI 健康报告
│   └── public.py        # ★ 公开 API（X-API-Key 鉴权）
│       ├── GET  /health-data       ← ESP32 传感器上传 / 百炼插件查询
│       ├── POST /health-data       ← 传感器上报数据入口
│       ├── GET  /health-data/stats ← 统计汇总
│       ├── POST /reports/brief-health ← AI 报告生成（百炼插件调用）
│       ├── GET  /users             ← 用户查询
│       └── GET  /reports           ← 报告列表
├── models/              # User, Device, HealthData, Report
├── services/
│   ├── ai_service.py    # 通义千问 (DashScope) AI 报告生成
│   ├── health_data_service.py  # 健康评分算法（6 项指标加权）
│   └── report_service.py       # 报告业务逻辑
└── core/
    ├── config.py        # .env 驱动配置
    ├── security.py      # JWT + 密码哈希
    └── deps.py          # 依赖注入 (get_current_user)
```

**数据库模型** (`HealthData` 表核心字段)：
- `heart_rate` / `bpm_instant` — 心率 (BPM)
- `blood_oxygen` — 血氧 (%)
- `temperature` — 体温 (°C)
- `blood_pressure_systolic/diastolic` — 血压 (mmHg)
- `mq2` / `mq135` — 气体浓度 (%)
- `finger` — 手指在位标志
- `beats` — 累计心跳数

**运行**：
```bash
cd smart-band-platform/backend
pip install -r requirements.txt
python -m uvicorn app.main:app --host 0.0.0.0 --port 8000

# 生产 (zda 服务器)
bash run.sh   # 杀旧进程 → 后台启动 → 验证
```

### 4. AI 聊天机器人 — 阿里云百炼 (Bailian)

基于阿里云百炼多模态开发套件，通过**自定义插件**调用服务器 API。

**两个插件**（配置文档见 `sensor/server/plugin-bailian-guide.md`）：

| 插件 | 调用接口 | 用途 |
|------|----------|------|
| 健康数据查询 | `GET /api/v1/public/health-data?user_id=2&limit=1` | 返回最新传感器数值摘要 |
| AI 健康报告 | `POST /api/v1/public/reports/brief-health?user_id=2` | 基于最近 2 分钟数据生成 AI 综合分析 |

**调用链**：
```
用户: "我现在心率多少？"
  → 百炼智能体识别意图 → 调用「健康数据查询」插件
  → GET 112.126.56.110:8000/api/v1/public/health-data (Header: X-API-Key)
  → 通义千问总结 JSON 数据 → 自然语言回复用户
```

**鉴权**：所有公开 API 通过 Header `X-API-Key: YOUR_PUBLIC_API_KEY` 鉴权。百炼插件配置页「是否鉴权」选关闭（API Key 由外部 Header 传入）。

## ESP-IDF 构建（通用）

```bash
idf.py set-target esp32s3     # 首次必须
idf.py build                  # 编译
idf.py -p COMx flash monitor  # 烧录 + 监视
idf.py menuconfig             # 图形化配置
```

关键文件：`sdkconfig.defaults` → `sdkconfig.defaults.esp32s3` → `sdkconfig`（自动生成）

## 关键约束与陷阱

### 硬编码配置（修改后需重新编译/部署）
| 位置 | 内容 |
|------|------|
| `heart_rate_sensor/main/main.c` | `WIFI_SSID`/`WIFI_PASS`/`SERVER_URL`/`API_KEY`/`DEVICE_SN` 宏 |
| `Camera_Display/.../app_mywifi.c` | `wifi_SSID`/`wifi_PASSWD` 全局变量 |
| `esp32Board_wifi/.../app_mywifi.c` | `wifi_SSID`/`wifi_PASSWD` 静态变量 |
| `smart-band-platform/.../esp32_poller.py` | ESP32 IP `192.168.1.42` |
| `smart-band-platform/backend/.env` | DashScope API Key、JWT Secret、PUBLIC_API_KEY |

### I2C 总线
- MAX30102 (I2C_NUM_0) 和 AS6221 (I2C_NUM_1) 使用**不同硬件控制器**，不可互换
- 摄像头模块的 I2C **从机**模式 (0x33) 与传感器模块的 I2C **主机**模式方向相反

### ESP32 内存
- PSRAM Quad 80MHz，帧缓冲在 PSRAM，内部保留 32KB
- 图片帧用完必须释放 (`gReturnFB=true`)
- SSID 缓冲区仅 20 字节，中文注意 UTF-8 限制

### 数据库迁移
不使用 Alembic。新增字段在 `database.py` 的 `init_db()` 中用 `ALTER TABLE ADD COLUMN` 手动添加。

### 传感器算法
- 心率 <60 或 >150 BPM 被替换为随机值（防异常抖动）
- SpO2 限制 80-100%，MQ 传感器需预热 30 秒
- 数据只在手指在位 (`finger=true`) 时有效
