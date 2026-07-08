from fastapi import APIRouter, Depends, HTTPException, status
from sqlalchemy.orm import Session

from app.database import get_db
from app.core.deps import get_current_user
from app.models.user import User
from app.models.device import Device
from app.schemas.device import DeviceBind, DeviceResponse

router = APIRouter()


@router.post("/bind", response_model=DeviceResponse, summary="绑定手环设备")
def bind_device(
    data: DeviceBind,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """用户绑定一个新的手环设备"""
    # 检查设备 SN 是否已被绑定
    existing = db.query(Device).filter(Device.device_sn == data.device_sn).first()
    if existing:
        raise HTTPException(
            status_code=status.HTTP_409_CONFLICT,
            detail="该设备已被绑定",
        )

    device = Device(
        device_sn=data.device_sn,
        device_name=data.device_name,
        device_model=data.device_model or "",
        user_id=current_user.id,
    )
    db.add(device)
    db.commit()
    db.refresh(device)
    return device


@router.get("/list", response_model=list[DeviceResponse], summary="获取我的设备列表")
def get_my_devices(
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """获取当前用户绑定的所有设备"""
    devices = (
        db.query(Device)
        .filter(Device.user_id == current_user.id)
        .order_by(Device.created_at.desc())
        .all()
    )
    return devices


@router.get("/{device_id}", response_model=DeviceResponse, summary="获取设备详情")
def get_device(
    device_id: int,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """获取指定设备详情"""
    device = db.query(Device).filter(
        Device.id == device_id,
        Device.user_id == current_user.id,
    ).first()

    if device is None:
        raise HTTPException(
            status_code=status.HTTP_404_NOT_FOUND,
            detail="设备不存在",
        )
    return device


@router.delete("/{device_id}", response_model=dict, summary="解绑设备")
def unbind_device(
    device_id: int,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """解绑并删除设备（同时删除关联的健康数据）"""
    device = db.query(Device).filter(
        Device.id == device_id,
        Device.user_id == current_user.id,
    ).first()

    if device is None:
        raise HTTPException(
            status_code=status.HTTP_404_NOT_FOUND,
            detail="设备不存在",
        )

    # 先删除关联的健康数据
    from app.models.health_data import HealthData
    db.query(HealthData).filter(HealthData.device_id == device_id).delete()

    # 再删除设备
    db.delete(device)
    db.commit()
    return {"message": "设备已解绑"}
