from datetime import datetime

from sqlalchemy import DateTime, Integer, Float, Boolean, ForeignKey, func
from sqlalchemy.orm import Mapped, mapped_column, relationship

from app.database import Base


class HealthData(Base):
    """健康数据表 — 存储手环上报的身体指标"""
    __tablename__ = "health_data"

    id: Mapped[int] = mapped_column(primary_key=True, autoincrement=True)
    user_id: Mapped[int] = mapped_column(ForeignKey("users.id"), nullable=False, index=True, comment="用户ID")
    device_id: Mapped[int] = mapped_column(ForeignKey("devices.id"), nullable=False, index=True, comment="设备ID")

    # 心率
    heart_rate: Mapped[int] = mapped_column(Integer, nullable=True, comment="心率 | 4拍移动平均 (bpm)")
    bpm_instant: Mapped[float] = mapped_column(Float, nullable=True, comment="瞬时心率 (bpm)")

    # 血压
    blood_pressure_systolic: Mapped[int] = mapped_column(Integer, nullable=True, comment="收缩压 (mmHg)")
    blood_pressure_diastolic: Mapped[int] = mapped_column(Integer, nullable=True, comment="舒张压 (mmHg)")

    # 血氧
    blood_oxygen: Mapped[float] = mapped_column(Float, nullable=True, comment="血氧饱和度 (%)")

    # 体温
    temperature: Mapped[float] = mapped_column(Float, nullable=True, comment="体温 (°C) | AS6221 ±0.09°C")

    # 呼吸频率
    respiratory_rate: Mapped[int] = mapped_column(Integer, nullable=True, comment="呼吸频率 (次/分钟)")

    # 累计心跳数
    beats: Mapped[int] = mapped_column(Integer, nullable=True, comment="ESP32 累计检测心跳数")

    # 手指检测
    finger: Mapped[bool] = mapped_column(Boolean, nullable=True, comment="手指是否在传感器上")

    # 气体传感器浓度
    mq2: Mapped[float] = mapped_column(Float, nullable=True, comment="MQ-2 烟雾/可燃气体浓度 % (GPIO2/ADC1_CH1)")
    mq135: Mapped[float] = mapped_column(Float, nullable=True, comment="MQ-135 空气质量/有害气体浓度 % (GPIO1/ADC1_CH0)")

    # 数据记录时间（手环采集的时间）
    recorded_at: Mapped[datetime] = mapped_column(DateTime, nullable=False, index=True, comment="数据采集时间")

    # 入库时间
    created_at: Mapped[datetime] = mapped_column(DateTime, server_default=func.now())

    # 关联
    user = relationship("User", back_populates="health_data")
    device = relationship("Device", back_populates="health_data")

    def __repr__(self) -> str:
        return f"<HealthData(user_id={self.user_id}, recorded_at={self.recorded_at})>"
