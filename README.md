# 中医四诊仪 — 智能健康诊断系统

基于 ESP32-S3 + Python + AI 大模型的综合健康监测与诊断平台，融合中医四诊（望、闻、问、切）理念，通过多传感器采集生理数据，结合阿里云通义千问大模型提供智能化健康分析。

## 系统架构

```
┌──────────────────────────────────────────────────────────────────────────┐
│                           四诊仪 完整系统                                  │
│                                                                          │
│  ┌────────────────────────┐         HTTP POST        ┌──────────────────┐│
│  │ 传感器模块 (ESP32-S3)   │ ────────────────────────→ │  云端服务器       ││
│  │ MAX30102 心率/血氧(切诊) │  /api/v1/public/         │  FastAPI + AI    ││
│  │ AS6221   体温          │                          │  112.126.56.110  ││
│  │ MQ-2/135 气体 (闻诊)    │                          │  :8000           ││
│  └────────────────────────┘                          └────────┬─────────┘│
│                                                               │          │
│  ┌────────────────────────┐                                   │ HTTP GET │
│  │ 摄像头模块 (ESP32-S3)   │                                   ▼          │
│  │ GC2145 面诊/舌诊(望诊)  │                        ┌──────────────────┐  │
│  │ AI 人脸/颜色检测        │                        │  AI 聊天机器人    │  │
│  │ MJPEG 视频流            │                        │  阿里云百炼 插件  │  │
│  └────────────────────────┘                        │  + 通义千问 LLM  │  │
│                                                     └──────────────────┘  │
└──────────────────────────────────────────────────────────────────────────┘
```

### 四诊对应关系

| 中医四诊 | 硬件/模块 | 采集数据 |
|----------|-----------|----------|
| **望诊** (观察) | ESP32-S3 AI 摄像头 | 面部/舌苔图像、颜色分析、人脸检测 |
| **闻诊** (嗅闻) | MQ-2/MQ-135 气体传感器 | 空气质量、有害气体浓度 |
| **问诊** (询问) | AI 百炼聊天机器人 | 自然语言健康问答、AI 报告生成 |
| **切诊** (切脉) | MAX30102 + AS6221 | 心率 (BPM)、血氧 (SpO2)、体温 (°C) |

### 数据流

```
1. 传感器采集 → ESP32 HTTP POST → 服务器存储 (SQLite/MySQL)
2. 用户对话 → 百炼 AI 智能体 → 自定义插件 → 服务器 API → 通义千问总结 → 回复用户
3. 摄像头 AI 检测 → 串口/I2C 输出 → 上位机处理
```

## 项目结构

```
四诊仪/
├── sensor/                         # 传感器子系统
│   ├── heart_rate_sensor/          #   ESP32-S3 固件 (心率/血氧/体温/气体)
│   ├── server/                     #   PC 接收服务 + 实时仪表盘
│   └── EV9-AS6221/                #   AS6221 多平台驱动示例
├── Camera_Display/                 # AI 摄像头子系统 (亚博智能开发板)
│   ├── components/                 #   ESP-IDF 组件 (摄像头驱动/HTTP/mDNS/AI)
│   └── esp32Board_wifi/           #   固件主程序
├── esp32Board_wifi/                # 摄像头 + WiFi 配网子系统
├── smart-band-platform/            # 云端后端服务
│   └── backend/
│       ├── app/                    #   FastAPI 应用
│       │   ├── api/v1/             #     REST API (认证/设备/健康数据/报告)
│       │   ├── models/             #     SQLAlchemy 数据模型
│       │   ├── services/           #     业务逻辑 + AI 服务
│       │   └── core/               #     配置/安全/依赖注入
│       └── static/                 #   Vue.js 前端 (已构建)
└── .gitignore
```

## 快速开始

### 环境要求

- **ESP32 固件**: ESP-IDF v5.x ([安装指南](https://docs.espressif.com/projects/esp-idf/zh_CN/latest/))
- **后端服务**: Python 3.10+、pip
- **AI 聊天**: 阿里云百炼账号 + DashScope API Key

### 1. 传感器固件 (ESP32-S3)

```bash
cd sensor/heart_rate_sensor

# 配置 WiFi 和服务器地址 (main/main.c)
#   WIFI_SSID / WIFI_PASS → 你的 WiFi
#   SERVER_URL → 你的服务器地址
#   API_KEY / DEVICE_SN → 你的 API Key

idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

### 2. 摄像头固件 (ESP32-S3)

```bash
cd Camera_Display/esp32Board_wifi
# 或 cd esp32Board_wifi (带 WiFi 配网功能)

idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

### 3. 后端服务

```bash
cd smart-band-platform/backend

# 安装依赖
pip install -r requirements.txt

# 配置环境变量
cp .env.example .env
# 编辑 .env 填入真实的 API Key

# 启动服务
python -m uvicorn app.main:app --host 0.0.0.0 --port 8000 --reload

# 访问
# API 文档: http://localhost:8000/docs
# 前端页面: http://localhost:8000
```

### 4. 百炼 AI 插件配置

详见 `sensor/server/plugin-bailian-guide.md`，包含两个自定义插件：
- **健康数据查询**: 获取最新传感器数据摘要
- **AI 健康报告**: 基于最近 2 分钟数据生成综合分析

## API 概览

| 端点 | 方法 | 说明 | 鉴权 |
|------|------|------|------|
| `/api/v1/auth/register` | POST | 用户注册 | 无 |
| `/api/v1/auth/login` | POST | 用户登录 | 无 |
| `/api/v1/users/me` | GET | 当前用户信息 | JWT |
| `/api/v1/devices` | GET/POST | 设备管理 | JWT |
| `/api/v1/health-data` | GET/POST | 健康数据 | JWT |
| `/api/v1/public/health-data` | GET/POST | 公开数据接口 | X-API-Key |
| `/api/v1/public/reports/brief-health` | POST | AI 报告生成 | X-API-Key |
| `/health` | GET | 健康检查 | 无 |

## 技术栈

| 层 | 技术 |
|----|------|
| 嵌入式 | ESP-IDF v5.x, FreeRTOS, C |
| 后端 | FastAPI, SQLAlchemy, SQLite/MySQL |
| 前端 | Vue.js 3 (SPA) |
| AI | 阿里云 DashScope (通义千问), 百炼插件平台 |
| 部署 | Docker, uvicorn |

## 注意事项

- **WiFi 凭据**: 固件中 `WIFI_SSID`/`WIFI_PASS` 需替换为实际值后编译
- **服务器地址**: `SERVER_URL` 宏需指向你的服务器 IP
- **API Key**: 在 `.env` 和固件中配置 `DASHSCOPE_API_KEY` 和 `PUBLIC_API_KEY`
- **传感器预热**: MQ-2/MQ-135 气体传感器需预热 30 秒后读数才稳定
- **手指在位**: 心率/血氧数据仅在 `finger=true` 时有效

## 许可证

MIT License
