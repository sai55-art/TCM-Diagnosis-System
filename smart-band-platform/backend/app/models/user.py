from datetime import datetime

from sqlalchemy import String, DateTime, Float, Integer, Text, func
from sqlalchemy.orm import Mapped, mapped_column, relationship

from app.database import Base


class User(Base):
    """用户表"""
    __tablename__ = "users"

    id: Mapped[int] = mapped_column(primary_key=True, autoincrement=True)
    username: Mapped[str] = mapped_column(String(50), unique=True, nullable=False, index=True)
    email: Mapped[str] = mapped_column(String(100), unique=True, nullable=False)
    phone: Mapped[str] = mapped_column(String(20), nullable=True, default="")
    hashed_password: Mapped[str] = mapped_column(String(255), nullable=False)
    avatar: Mapped[str] = mapped_column(String(255), nullable=True, default="")
    # 用户画像字段
    height: Mapped[float] = mapped_column(Float, nullable=True, default=None, comment="身高(cm)")
    weight: Mapped[float] = mapped_column(Float, nullable=True, default=None, comment="体重(kg)")
    age: Mapped[int] = mapped_column(Integer, nullable=True, default=None, comment="年龄")
    gender: Mapped[str] = mapped_column(String(10), nullable=True, default=None, comment="性别: 男/女/其他")
    notes: Mapped[str] = mapped_column(Text, nullable=True, default="", comment="备注: 疾病、注意事项等")
    is_active: Mapped[bool] = mapped_column(default=True)
    created_at: Mapped[datetime] = mapped_column(DateTime, server_default=func.now())
    updated_at: Mapped[datetime] = mapped_column(DateTime, server_default=func.now(), onupdate=func.now())

    # 关联
    devices = relationship("Device", back_populates="user", lazy="dynamic")
    health_data = relationship("HealthData", back_populates="user", lazy="dynamic")
    reports = relationship("Report", back_populates="user", lazy="dynamic")

    def __repr__(self) -> str:
        return f"<User(id={self.id}, username={self.username})>"
