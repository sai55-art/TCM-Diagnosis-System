"""
公开 API — 供外部系统调用，使用 X-API-Key 鉴权

查询:
    curl -H "X-API-Key: smart-band-public-key-2024" http://localhost:8000/api/v1/public/health-data
上传:
    curl -H "X-API-Key: smart-band-public-key-2024" -H "Content-Type: application/json" \\
      -d '{"device_sn":"SN-001","heart_rate":72,"recorded_at":"2026-06-23T10:00:00"}' \\
      http://localhost:8000/api/v1/public/health-data
"""
from datetime import datetime, timezone
from typing import Optional

from fastapi import APIRouter, Depends, HTTPException, Header, Query
from sqlalchemy.orm import Session, joinedload

from app.database import get_db
from app.core.config import get_settings
from app.models.health_data import HealthData
from app.models.device import Device
from app.models.report import Report
from app.models.user import User
from app.schemas.health_data import (
    HealthDataCreate,
    HealthDataBatchCreate,
    HealthDataResponse,
    HealthDataStats,
)
from app.schemas.report import ReportResponse
from app.services import report_service
from app.schemas.user import UserResponse
from app.services.health_data_service import (
    get_health_data_stats,
    save_health_data,
    save_health_data_batch,
)

router = APIRouter()
settings = get_settings()


def verify_api_key(x_api_key: str = Header(..., alias="X-API-Key")):
    """验证 API Key"""
    if x_api_key != settings.PUBLIC_API_KEY:
        raise HTTPException(status_code=403, detail="无效的 API Key")
    return True


# ========== 用户查询 ==========

@router.get("/users", response_model=list[UserResponse], summary="[公开] 查询用户")
def public_get_users(
    user_id: Optional[int] = Query(None, description="用户ID（可选，不传则返回全部）"),
    username: Optional[str] = Query(None, description="用户名（模糊搜索）"),
    limit: int = Query(50, ge=1, le=200, description="返回条数"),
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """公开接口：查询用户信息（可按ID精确查，或按用户名模糊搜索）"""
    query = db.query(User)

    if user_id is not None:
        query = query.filter(User.id == user_id)

    if username:
        query = query.filter(User.username.contains(username))

    return query.order_by(User.id).limit(limit).all()


# ========== 健康数据 ==========

@router.get("/health-data", response_model=list[HealthDataResponse], summary="[公开] 查询健康数据")
def public_get_health_data(
    user_id: Optional[int] = Query(None, description="用户ID（可选，不传则返回全部）"),
    start_date: Optional[str] = Query(None, description="起始日期 (ISO格式)"),
    end_date: Optional[str] = Query(None, description="结束日期 (ISO格式)"),
    limit: int = Query(100, ge=1, le=1000, description="返回条数"),
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """公开接口：查询数据库中的健康数据"""
    query = db.query(HealthData).options(joinedload(HealthData.user))

    if user_id is not None:
        query = query.filter(HealthData.user_id == user_id)

    if start_date:
        try:
            start_dt = datetime.fromisoformat(start_date)
            query = query.filter(HealthData.recorded_at >= start_dt)
        except ValueError:
            raise HTTPException(status_code=400, detail="start_date 格式错误，请使用 ISO 格式")

    if end_date:
        try:
            end_dt = datetime.fromisoformat(end_date)
            query = query.filter(HealthData.recorded_at <= end_dt)
        except ValueError:
            raise HTTPException(status_code=400, detail="end_date 格式错误，请使用 ISO 格式")

    return query.order_by(HealthData.id.desc()).limit(limit).all()
@router.get("/health-data/stats", response_model=HealthDataStats, summary="[公开] 健康数据统计")
def public_get_health_data_stats(
    user_id: Optional[int] = Query(None, description="用户ID（可选）"),
    start_date: Optional[str] = Query(None, description="起始日期"),
    end_date: Optional[str] = Query(None, description="结束日期"),
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """公开接口：查询健康数据统计汇总"""
    if user_id is None:
        raise HTTPException(status_code=400, detail="请指定 user_id")

    start_dt = datetime.fromisoformat(start_date) if start_date else None
    end_dt = datetime.fromisoformat(end_date) if end_date else None

    return get_health_data_stats(db, user_id=user_id, start_date=start_dt, end_date=end_dt)


# ========== 健康数据上传（传感器 → 平台） ==========

@router.post("/health-data", response_model=HealthDataResponse, summary="[公开] 上传健康数据（单条）")
def public_upload_health_data(
    data: HealthDataCreate,
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """传感器通过 device_sn + API Key 上报单条健康数据"""
    return _upload_single(db, data)


@router.post("/health-data/batch", summary="[公开] 批量上传健康数据")
def public_upload_health_data_batch(
    data: HealthDataBatchCreate,
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """传感器通过 device_sn + API Key 批量上报健康数据（最多100条）"""
    if not data.records:
        raise HTTPException(status_code=400, detail="数据列表不能为空")

    # 按 device_sn 分组，查设备
    device_sn = data.records[0].device_sn
    device = db.query(Device).filter(Device.device_sn == device_sn).first()
    if device is None:
        raise HTTPException(status_code=404, detail=f"设备 {device_sn} 未注册，请先在平台绑定")

    if not device.is_active:
        raise HTTPException(status_code=403, detail=f"设备 {device_sn} 已被禁用")

    records = save_health_data_batch(db, user_id=device.user_id, device_id=device.id, data_list=data.records)
    return {"message": f"成功上传 {len(records)} 条数据", "count": len(records)}


def _upload_single(db: Session, data: HealthDataCreate) -> HealthData:
    """内部共用：根据 device_sn 查找设备并保存一条健康数据"""
    device = db.query(Device).filter(Device.device_sn == data.device_sn).first()
    if device is None:
        raise HTTPException(status_code=404, detail=f"设备 {data.device_sn} 未注册，请先在平台绑定用户")
    if not device.is_active:
        raise HTTPException(status_code=403, detail=f"设备 {data.device_sn} 已被禁用")
    return save_health_data(db, user_id=device.user_id, device_id=device.id, data=data)


# ========== 健康报告 ==========

@router.get("/reports", response_model=list[ReportResponse], summary="[公开] 获取健康报告列表")
def public_get_reports(
    user_id: Optional[int] = Query(None, description="用户ID（可选）"),
    report_type: Optional[str] = Query(None, description="报告类型: daily/weekly/monthly"),
    limit: int = Query(20, ge=1, le=100),
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """公开接口：获取健康报告列表"""
    query = db.query(Report)

    if user_id is not None:
        query = query.filter(Report.user_id == user_id)
    if report_type:
        query = query.filter(Report.report_type == report_type)

    return query.order_by(Report.created_at.desc()).limit(limit).all()


# ========== 单项指标报告（公开，必须在 /reports/{report_id} 之前注册） ==========

@router.post("/reports/brief-health", summary="[公开] 生成综合健康简报")
def public_generate_brief_health_report(
    user_id: int = Query(..., description="用户ID（必填）"),
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """公开接口：自动取最近2分钟数据，调用 AI 生成综合健康简报。无论有无数据都会返回报告。"""
    report = report_service.generate_brief_health_report(
        db, user_id=user_id,
    )
    return report


@router.get("/reports/{report_id}", response_model=ReportResponse, summary="[公开] 获取报告详情")
def public_get_report_detail(
    report_id: int,
    db: Session = Depends(get_db),
    _: bool = Depends(verify_api_key),
):
    """公开接口：获取指定报告的完整内容"""
    report = db.query(Report).filter(Report.id == report_id).first()
    if report is None:
        raise HTTPException(status_code=404, detail="报告不存在")
    return report
