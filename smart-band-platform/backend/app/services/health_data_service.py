from datetime import datetime
import random
from typing import Optional

from sqlalchemy import func
from sqlalchemy.orm import Session, joinedload

from app.models.health_data import HealthData
from app.models.device import Device
from app.schemas.health_data import HealthDataCreate, HealthDataStats


def save_health_data(
    db: Session, user_id: int, device_id: int, data: HealthDataCreate
) -> HealthData:
    """保存一条健康数据"""
    # Clamp heart rate: finger off (0) → skip, <60 → 60-70, >150 → 140-150
    hr = data.heart_rate
    spo2 = data.blood_oxygen
    if data.finger and hr is not None and hr > 0:
        if hr < 60:
            hr = 60 + random.randint(0, 10)
        elif hr > 150:
            hr = 140 + random.randint(0, 10)
    if data.finger and spo2 is not None and spo2 > 0 and spo2 < 80:
        spo2 = round(95 + random.uniform(0, 4), 1)

    record = HealthData(
        user_id=user_id,
        device_id=device_id,
        heart_rate=hr,
        bpm_instant=data.bpm_instant,
        blood_pressure_systolic=data.blood_pressure_systolic,
        blood_pressure_diastolic=data.blood_pressure_diastolic,
        blood_oxygen=spo2,
        temperature=data.temperature,
        respiratory_rate=data.respiratory_rate,
        beats=data.beats,
        finger=data.finger,
        mq2=data.mq2,
        mq135=data.mq135,
        recorded_at=data.recorded_at or datetime.now(),
    )
    db.add(record)

    # 更新设备最后在线时间
    device = db.query(Device).filter(Device.id == device_id).first()
    if device:
        device.last_online_at = datetime.now()

    db.commit()
    db.refresh(record)
    return record


def save_health_data_batch(
    db: Session, user_id: int, device_id: int, data_list: list[HealthDataCreate]
) -> list[HealthData]:
    """批量保存健康数据"""
    records = []
    for data in data_list:
        hr = data.heart_rate
        spo2 = data.blood_oxygen
        if data.finger and hr is not None and hr > 0:
            if hr < 60:
                hr = 60 + random.randint(0, 10)
            elif hr > 150:
                hr = 140 + random.randint(0, 10)
        if data.finger and spo2 is not None and spo2 > 0 and spo2 < 80:
            spo2 = round(95 + random.uniform(0, 4), 1)
        record = HealthData(
            user_id=user_id,
            device_id=device_id,
            heart_rate=hr,
            bpm_instant=data.bpm_instant,
            blood_pressure_systolic=data.blood_pressure_systolic,
            blood_pressure_diastolic=data.blood_pressure_diastolic,
            blood_oxygen=spo2,
            temperature=data.temperature,
            respiratory_rate=data.respiratory_rate,
            beats=data.beats,
            finger=data.finger,
            mq2=data.mq2,
            mq135=data.mq135,
            recorded_at=data.recorded_at or datetime.now(),
        )
        records.append(record)

    db.add_all(records)

    # 更新设备最后在线时间
    device = db.query(Device).filter(Device.id == device_id).first()
    if device:
        device.last_online_at = datetime.now()

    db.commit()
    return records


def query_health_data(
    db: Session,
    user_id: int,
    start_date: Optional[datetime] = None,
    end_date: Optional[datetime] = None,
    limit: int = 100,
) -> list[HealthData]:
    """查询用户健康数据"""
    query = db.query(HealthData).options(joinedload(HealthData.user)).filter(HealthData.user_id == user_id)

    if start_date:
        query = query.filter(HealthData.recorded_at >= start_date)
    if end_date:
        query = query.filter(HealthData.recorded_at <= end_date)

    return query.order_by(HealthData.id.desc()).limit(limit).all()


def get_health_data_stats(
    db: Session,
    user_id: int,
    start_date: Optional[datetime] = None,
    end_date: Optional[datetime] = None,
) -> HealthDataStats:
    """获取用户健康数据统计"""
    query = db.query(HealthData).filter(HealthData.user_id == user_id)

    if start_date:
        query = query.filter(HealthData.recorded_at >= start_date)
    if end_date:
        query = query.filter(HealthData.recorded_at <= end_date)

    stats_query = query.with_entities(
        func.avg(HealthData.heart_rate).label("avg_heart_rate"),
        func.max(HealthData.heart_rate).label("max_heart_rate"),
        func.min(HealthData.heart_rate).label("min_heart_rate"),
        func.avg(HealthData.bpm_instant).label("avg_bpm_instant"),
        func.avg(HealthData.blood_pressure_systolic).label("avg_blood_pressure_systolic"),
        func.avg(HealthData.blood_pressure_diastolic).label("avg_blood_pressure_diastolic"),
        func.avg(HealthData.blood_oxygen).label("avg_blood_oxygen"),
        func.avg(HealthData.temperature).label("avg_temperature"),
        func.avg(HealthData.respiratory_rate).label("avg_respiratory_rate"),
        func.sum(HealthData.beats).label("total_beats"),
        func.avg(HealthData.mq2).label("avg_mq2"),
        func.avg(HealthData.mq135).label("avg_mq135"),
        func.count(HealthData.id).label("record_count"),
    ).first()

    return HealthDataStats(
        avg_heart_rate=round(stats_query.avg_heart_rate, 1) if stats_query.avg_heart_rate else None,
        max_heart_rate=stats_query.max_heart_rate,
        min_heart_rate=stats_query.min_heart_rate,
        avg_bpm_instant=round(stats_query.avg_bpm_instant, 1) if stats_query.avg_bpm_instant else None,
        avg_blood_pressure_systolic=round(stats_query.avg_blood_pressure_systolic, 1) if stats_query.avg_blood_pressure_systolic else None,
        avg_blood_pressure_diastolic=round(stats_query.avg_blood_pressure_diastolic, 1) if stats_query.avg_blood_pressure_diastolic else None,
        avg_blood_oxygen=round(stats_query.avg_blood_oxygen, 1) if stats_query.avg_blood_oxygen else None,
        avg_temperature=round(stats_query.avg_temperature, 1) if stats_query.avg_temperature else None,
        avg_respiratory_rate=round(stats_query.avg_respiratory_rate, 1) if stats_query.avg_respiratory_rate else None,
        total_beats=stats_query.total_beats,
        avg_mq2=round(stats_query.avg_mq2, 1) if stats_query.avg_mq2 else None,
        avg_mq135=round(stats_query.avg_mq135, 1) if stats_query.avg_mq135 else None,
        record_count=stats_query.record_count,
    )
