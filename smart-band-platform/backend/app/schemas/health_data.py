from datetime import datetime
from typing import Optional
from pydantic import BaseModel, Field


class UserBrief(BaseModel):
    """健康数据中附带的用户简要信息"""
    id: int
    username: str
    height: Optional[float] = None
    weight: Optional[float] = None
    age: Optional[int] = None
    gender: Optional[str] = None
    notes: Optional[str] = None

    class Config:
        from_attributes = True


class HealthDataCreate(BaseModel):
    """手环上报健康数据"""
    device_sn: str = Field(..., description="设备序列号")
    heart_rate: Optional[int] = Field(None, ge=0, le=300, description="心率 | 4拍移动平均 (bpm)")
    bpm_instant: Optional[float] = Field(None, ge=0, le=300, description="瞬时心率 (bpm)")
    blood_pressure_systolic: Optional[int] = Field(None, ge=0, le=300, description="收缩压 (mmHg)")
    blood_pressure_diastolic: Optional[int] = Field(None, ge=0, le=200, description="舒张压 (mmHg)")
    blood_oxygen: Optional[float] = Field(None, ge=0, le=100, description="血氧饱和度 (%)")
    temperature: Optional[float] = Field(None, ge=30, le=45, description="体温 (°C)")
    respiratory_rate: Optional[int] = Field(None, ge=0, le=60, description="呼吸频率 (次/分钟)")
    beats: Optional[int] = Field(None, ge=0, description="累计心跳数")
    finger: Optional[bool] = Field(None, description="手指是否在传感器上")
    mq2: Optional[float] = Field(None, description="MQ-2 烟雾/可燃气体浓度 %")
    mq135: Optional[float] = Field(None, description="MQ-135 空气质量/有害气体浓度 %")
    recorded_at: Optional[datetime] = Field(default=None, description="数据采集时间")


class HealthDataBatchCreate(BaseModel):
    """批量上报健康数据"""
    records: list[HealthDataCreate] = Field(..., max_length=100, description="批量数据记录")


class HealthDataQuery(BaseModel):
    """查询健康数据"""
    start_date: Optional[datetime] = None
    end_date: Optional[datetime] = None
    limit: int = Field(100, ge=1, le=1000, description="返回条数")


class HealthDataResponse(BaseModel):
    """健康数据响应"""
    id: int
    user_id: int
    device_id: int
    user: Optional[UserBrief] = None
    heart_rate: Optional[int] = None
    bpm_instant: Optional[float] = None
    blood_pressure_systolic: Optional[int] = None
    blood_pressure_diastolic: Optional[int] = None
    blood_oxygen: Optional[float] = None
    temperature: Optional[float] = None
    respiratory_rate: Optional[int] = None
    beats: Optional[int] = None
    finger: Optional[bool] = None
    mq2: Optional[float] = None
    mq135: Optional[float] = None
    recorded_at: datetime
    created_at: datetime

    class Config:
        from_attributes = True


class HealthDataStats(BaseModel):
    """健康数据统计"""
    avg_heart_rate: Optional[float] = None
    max_heart_rate: Optional[int] = None
    min_heart_rate: Optional[int] = None
    avg_bpm_instant: Optional[float] = None
    avg_blood_pressure_systolic: Optional[float] = None
    avg_blood_pressure_diastolic: Optional[float] = None
    avg_blood_oxygen: Optional[float] = None
    avg_temperature: Optional[float] = None
    avg_respiratory_rate: Optional[float] = None
    avg_mq2: Optional[float] = None
    avg_mq135: Optional[float] = None
    total_beats: Optional[int] = None
    record_count: int
