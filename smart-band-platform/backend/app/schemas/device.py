from datetime import datetime
from typing import Optional
from pydantic import BaseModel, Field


class DeviceBind(BaseModel):
    """绑定设备"""
    device_sn: str = Field(..., max_length=100, description="设备序列号")
    device_name: str = Field(..., max_length=100, description="设备名称")
    device_model: Optional[str] = Field(None, max_length=50, description="设备型号")


class DeviceResponse(BaseModel):
    """设备信息响应"""
    id: int
    device_sn: str
    device_name: str
    device_model: str
    is_active: bool
    bind_at: datetime
    last_online_at: Optional[datetime] = None
    created_at: datetime

    class Config:
        from_attributes = True
