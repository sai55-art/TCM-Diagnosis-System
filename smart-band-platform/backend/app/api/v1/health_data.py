from datetime import datetime
from typing import Optional

from fastapi import APIRouter, Depends, HTTPException, status, Query
from sqlalchemy.orm import Session

from app.database import get_db
from app.core.deps import get_current_user
from app.models.user import User
from app.models.device import Device
from app.schemas.health_data import (
    HealthDataCreate,
    HealthDataBatchCreate,
    HealthDataQuery,
    HealthDataResponse,
    HealthDataStats,
)
from app.services import health_data_service

router = APIRouter()


@router.post("/upload", response_model=HealthDataResponse, summary="上报健康数据（单条）")
def upload_health_data(
    data: HealthDataCreate,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """手环设备上报单条健康数据"""
    # 根据 device_sn 查找设备
    device = db.query(Device).filter(
        Device.device_sn == data.device_sn,
        Device.user_id == current_user.id,
    ).first()

    if device is None:
        raise HTTPException(
            status_code=status.HTTP_404_NOT_FOUND,
            detail="设备未绑定，请先绑定设备",
        )

    if not device.is_active:
        raise HTTPException(
            status_code=status.HTTP_403_FORBIDDEN,
            detail="设备已被禁用",
        )

    record = health_data_service.save_health_data(
        db, user_id=current_user.id, device_id=device.id, data=data
    )
    return record


@router.post("/upload-batch", summary="批量上报健康数据")
def upload_health_data_batch(
    data: HealthDataBatchCreate,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """手环设备批量上报健康数据（最多100条）"""
    if not data.records:
        raise HTTPException(
            status_code=status.HTTP_400_BAD_REQUEST,
            detail="数据列表不能为空",
        )

    # 根据第一条数据的 device_sn 查找设备
    device_sn = data.records[0].device_sn
    device = db.query(Device).filter(
        Device.device_sn == device_sn,
        Device.user_id == current_user.id,
    ).first()

    if device is None:
        raise HTTPException(
            status_code=status.HTTP_404_NOT_FOUND,
            detail="设备未绑定，请先绑定设备",
        )

    records = health_data_service.save_health_data_batch(
        db, user_id=current_user.id, device_id=device.id, data_list=data.records
    )
    return {"message": f"成功上传 {len(records)} 条数据", "count": len(records)}


@router.get("/list", response_model=list[HealthDataResponse], summary="查询健康数据")
def get_health_data_list(
    start_date: Optional[str] = Query(None, description="起始日期"),
    end_date: Optional[str] = Query(None, description="结束日期"),
    limit: int = Query(100, ge=1, le=1000, description="返回条数"),
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """查询当前用户的健康数据"""
    start_dt = datetime.fromisoformat(start_date) if start_date else None
    end_dt = datetime.fromisoformat(end_date) if end_date else None

    records = health_data_service.query_health_data(
        db, user_id=current_user.id,
        start_date=start_dt, end_date=end_dt, limit=limit,
    )
    return records


@router.get("/stats", response_model=HealthDataStats, summary="健康数据统计")
def get_health_data_stats(
    start_date: Optional[str] = Query(None, description="起始日期"),
    end_date: Optional[str] = Query(None, description="结束日期"),
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """获取当前用户健康数据的统计汇总"""
    start_dt = datetime.fromisoformat(start_date) if start_date else None
    end_dt = datetime.fromisoformat(end_date) if end_date else None

    stats = health_data_service.get_health_data_stats(
        db, user_id=current_user.id,
        start_date=start_dt, end_date=end_dt,
    )
    return stats
