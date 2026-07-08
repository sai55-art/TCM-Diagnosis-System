from datetime import datetime

from sqlalchemy import String, DateTime, Boolean, ForeignKey, func
from sqlalchemy.orm import Mapped, mapped_column, relationship

from app.database import Base


class Device(Base):
    """手环设备表"""
    __tablename__ = "devices"

    id: Mapped[int] = mapped_column(primary_key=True, autoincrement=True)
    device_sn: Mapped[str] = mapped_column(String(100), unique=True, nullable=False, index=True, comment="设备序列号")
    device_name: Mapped[str] = mapped_column(String(100), nullable=False, comment="设备名称")
    device_model: Mapped[str] = mapped_column(String(50), nullable=True, default="", comment="设备型号")
    user_id: Mapped[int] = mapped_column(ForeignKey("users.id"), nullable=False, comment="所属用户ID")
    is_active: Mapped[bool] = mapped_column(Boolean, default=True, comment="是否启用")
    bind_at: Mapped[datetime] = mapped_column(DateTime, server_default=func.now(), comment="绑定时间")
    last_online_at: Mapped[datetime] = mapped_column(DateTime, nullable=True, comment="最后在线时间")
    created_at: Mapped[datetime] = mapped_column(DateTime, server_default=func.now())

    # 关联
    user = relationship("User", back_populates="devices")
    health_data = relationship("HealthData", back_populates="device", lazy="dynamic")

    def __repr__(self) -> str:
        return f"<Device(sn={self.device_sn}, name={self.device_name})>"
