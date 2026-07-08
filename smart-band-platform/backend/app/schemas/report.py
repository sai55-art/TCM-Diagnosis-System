from datetime import datetime
from typing import Optional
from pydantic import BaseModel, Field


class ReportGenerate(BaseModel):
    """请求生成健康报告"""
    report_type: str = Field("daily", description="报告类型: daily, weekly, monthly")
    start_date: datetime = Field(..., description="数据起始日期")
    end_date: datetime = Field(..., description="数据结束日期")


class ReportResponse(BaseModel):
    """健康报告响应"""
    id: int
    user_id: int
    report_type: str
    start_date: datetime
    end_date: datetime
    health_score: Optional[int] = None
    summary: Optional[str] = None
    analysis: Optional[str] = None
    suggestions: Optional[str] = None
    warnings: Optional[str] = None
    full_report: Optional[str] = None
    status: str
    generated_at: Optional[datetime] = None
    created_at: datetime

    class Config:
        from_attributes = True


