from fastapi import APIRouter, Depends, HTTPException, status
from sqlalchemy.orm import Session
from loguru import logger

from app.database import get_db
from app.core.deps import get_current_user
from app.models.user import User
from app.schemas.report import (
    ReportGenerate,
    ReportResponse,
)
from app.services import report_service

router = APIRouter()


@router.post("/generate", response_model=ReportResponse, summary="生成健康报告")
def generate_report(
    data: ReportGenerate,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """根据指定时间段的健康数据，调用 AI 生成健康报告"""
    if data.end_date < data.start_date:
        raise HTTPException(
            status_code=status.HTTP_400_BAD_REQUEST,
            detail="结束日期不能早于起始日期",
        )

    logger.info(f"用户 {current_user.id} 请求生成 {data.report_type} 报告")
    report = report_service.create_report(
        db,
        user_id=current_user.id,
        report_type=data.report_type,
        start_date=data.start_date,
        end_date=data.end_date,
    )

    if report.status == "failed":
        raise HTTPException(
            status_code=status.HTTP_500_INTERNAL_SERVER_ERROR,
            detail=f"报告生成失败: {report.summary or '未知错误'}",
        )

    return report


@router.get("/list", response_model=list[ReportResponse], summary="获取报告列表")
def get_report_list(
    report_type: str = None,
    limit: int = 20,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """获取当前用户的健康报告列表"""
    reports = report_service.get_user_reports(
        db, user_id=current_user.id,
        report_type=report_type, limit=limit,
    )
    return reports


# ========== 综合健康简报（必须在 /{report_id} 之前注册，避免路由冲突） ==========

@router.post("/brief-health", summary="生成综合健康简报")
def generate_brief_health_report(
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """自动取最近2分钟数据，调用 AI 生成综合健康简报（心率+血氧+气体），结果入库"""
    logger.info(f"用户 {current_user.id} 请求生成综合健康简报")
    report = report_service.generate_brief_health_report(
        db, user_id=current_user.id,
    )
    if report is None:
        return {"message": "该段时间内没有健康数据，无法生成报告"}
    return report


@router.get("/{report_id}", response_model=ReportResponse, summary="获取报告详情")
def get_report_detail(
    report_id: int,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """获取指定报告的完整内容"""
    report = report_service.get_report_detail(
        db, report_id=report_id, user_id=current_user.id,
    )

    if report is None:
        raise HTTPException(
            status_code=status.HTTP_404_NOT_FOUND,
            detail="报告不存在",
        )
    return report


@router.delete("/{report_id}", summary="删除健康报告")
def delete_report(
    report_id: int,
    current_user: User = Depends(get_current_user),
    db: Session = Depends(get_db),
):
    """删除指定报告"""
    success = report_service.delete_report(
        db, report_id=report_id, user_id=current_user.id,
    )
    if not success:
        raise HTTPException(
            status_code=status.HTTP_404_NOT_FOUND,
            detail="报告不存在",
        )
    return {"message": "报告已删除"}
