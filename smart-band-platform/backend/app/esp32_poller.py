"""
ESP32-S3 传感器轮询模块
在后端启动时自动运行，定时拉取 ESP32 数据并写入数据库。
"""
import threading
import time
from datetime import datetime, timezone

import requests

from app.core.logger_config import sensor_logger

logger = sensor_logger

ESP32_URL = "http://192.168.1.42/api/latest"
DEVICE_SN = "device_sn"
POLL_INTERVAL = 2  # 秒
TIMEOUT = 5  # 秒
SKIP_NO_FINGER = True


def _poll_esp32():
    """后台线程：持续轮询 ESP32 并写入数据库"""
    from app.database import SessionLocal
    from app.models.device import Device
    from app.models.health_data import HealthData

    logger.info(f"ESP32 Poller starting | url={ESP32_URL} | device={DEVICE_SN} | interval={POLL_INTERVAL}s")
    if SKIP_NO_FINGER:
        logger.info("Finger detection: ON (will skip when finger off)")

    success = 0
    fail = 0
    skip = 0

    while True:
        try:
            # 1. 拉取 ESP32 数据
            resp = requests.get(ESP32_URL, timeout=TIMEOUT)
            data = resp.json()

            # 2. 手指检测
            finger_on = data.get("finger", False)
            if SKIP_NO_FINGER and not finger_on:
                skip += 1
                if skip % 30 == 0:  # 每 60 秒打印一次
                    logger.info(f"Skipped {skip} times (finger off sensor)")
                time.sleep(POLL_INTERVAL)
                continue

            # 3. 映射数据
            bpm_avg = data.get("bpm_avg", 0.0)
            heart_rate = round(bpm_avg) if bpm_avg > 0 else None
            bpm_inst = data.get("bpm_inst", 0.0)
            bpm_instant = round(bpm_inst, 1) if bpm_inst > 0 else None
            spo2 = data.get("spo2", 0.0)
            blood_oxygen = round(spo2, 1) if spo2 > 0 else None
            body_temp = data.get("body_temp", 0.0)
            temperature = round(body_temp, 2) if body_temp > 0 else None
            beats = data.get("beats", 0)
            mq2 = data.get("mq2")
            mq135 = data.get("mq135")

            # 4. 写入数据库
            db = SessionLocal()
            try:
                device = db.query(Device).filter(Device.device_sn == DEVICE_SN).first()
                if device is None:
                    logger.error(f"Device '{DEVICE_SN}' not found in database!")
                    time.sleep(10)
                    continue

                record = HealthData(
                    user_id=device.user_id,
                    device_id=device.id,
                    heart_rate=heart_rate,
                    bpm_instant=bpm_instant,
                    blood_oxygen=blood_oxygen,
                    temperature=temperature,
                    beats=beats if beats > 0 else None,
                    finger=finger_on,
                    mq2=round(mq2, 2) if mq2 is not None else None,
                    mq135=round(mq135, 2) if mq135 is not None else None,
                    recorded_at=datetime.now(timezone.utc).replace(tzinfo=None),
                )
                db.add(record)
                db.commit()

                success += 1
                bpm_s = str(heart_rate) if heart_rate else "-"
                spo2_s = f"{blood_oxygen}%" if blood_oxygen else "-"
                temp_s = f"{temperature}°C" if temperature else "-"
                mq2_s = f"{mq2}%" if mq2 is not None else "-"
                mq135_s = f"{mq135}%" if mq135 is not None else "-"
                logger.info(
                    f"#{success} BPM:{bpm_s} SpO2:{spo2_s} "
                    f"Temp:{temp_s} Beats:{beats} "
                    f"MQ2:{mq2_s} MQ135:{mq135_s} "
                    f"id={record.id}"
                )
            finally:
                db.close()

        except requests.exceptions.ConnectionError:
            fail += 1
            if fail <= 1 or fail % 30 == 0:
                logger.warning(f"ESP32 unreachable ({ESP32_URL}), fail #{fail}")
        except Exception as e:
            fail += 1
            logger.error(f"Poll error: {type(e).__name__}: {e}")

        time.sleep(POLL_INTERVAL)


def start_poller():
    """启动 ESP32 轮询后台线程"""
    thread = threading.Thread(target=_poll_esp32, daemon=True, name="esp32-poller")
    thread.start()
    logger.info("ESP32 poller thread started")
    return thread
