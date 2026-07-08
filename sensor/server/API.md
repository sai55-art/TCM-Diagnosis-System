# ESP32-S3 Health Monitor API

ESP32 直连 WiFi 后运行轻量 HTTP 服务，任何设备同网段即可 GET 数据。

## 连接信息

- **协议**: HTTP/1.1
- **端口**: 80
- **ESP32 IP**: 查看串口输出 `sta ip: x.x.x.x` 或路由器后台

## 端点

### GET `/api/latest`

返回最新的传感器读数。

```bash
curl http://192.168.1.42/api/latest
```

**响应 200 OK** — `Content-Type: application/json`

```json
{
  "bpm_inst": 72.5,
  "bpm_avg": 74.0,
  "spo2": 98.2,
  "finger": true,
  "beats": 1245,
  "body_temp": 36.52,
  "mq2": 15.5,
  "mq135": 42.3
}
```

| 字段 | 类型 | 单位 | 说明 |
|------|------|------|------|
| `bpm_inst` | float | BPM | 上一次心跳瞬时值 |
| `bpm_avg` | float | BPM | 最近 4 拍移动平均 |
| `spo2` | float | % | 血氧饱和度 (80-100) |
| `finger` | bool | — | 手指是否在传感器上 |
| `beats` | int | — | 累计检测心跳数 |
| `body_temp` | float | °C | 体温 (AS6221, ±0.09°C) |
| `mq2` | float | % | MQ-2 烟雾/可燃气体浓度 (GPIO2/ADC1_CH1) |
| `mq135` | float | % | MQ-135 空气质量/有害气体浓度 (GPIO1/ADC1_CH0) |

**注意**:
- 心率 < 60 会替换为 60-70 随机值，> 150 替换为 140-150 随机值（防异常值）。心跳检测不到时 BPM 为 0
- `body_temp` 当前为模拟值 (36.2-36.8)，后续切换为真实 AS6221 读数
- `mq2`/`mq135` 为百分比读数 (0-100%)，预热 30 秒后有效

### GET `/`

简易仪表盘 HTML 页面，每 2 秒自动刷新。

### 跨域

响应头已包含 `Access-Control-Allow-Origin: *`，浏览器直连无障碍。

## 客户端示例

### Python

```python
import requests, time

while True:
    r = requests.get("http://192.168.1.42/api/latest")
    data = r.json()
    print(f"BPM: {data['bpm_avg']:.1f}  SpO2: {data['spo2']:.1f}%  "
          f"Body: {data['body_temp']:.2f}°C  "
          f"MQ2: {data['mq2']:.1f}%  MQ135: {data['mq135']:.1f}%")
    time.sleep(2)
```

### JavaScript (浏览器)

```javascript
fetch("http://192.168.1.42/api/latest")
  .then(r => r.json())
  .then(d => console.log(d));
```

### curl

```bash
watch -n 2 'curl -s http://192.168.1.42/api/latest | json_pp'
```

## 注意事项

- 建议轮询间隔 **1-2 秒**
- 同时连接数建议不超过 5 个（ESP32 资源有限）
- 所有字段均为可选（缺失时默认为 0/false）
