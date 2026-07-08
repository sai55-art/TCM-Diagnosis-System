from datetime import datetime

from sqlalchemy import String, DateTime, Integer, Float, ForeignKey, func, Text
from sqlalchemy.orm import Mapped, mapped_column, relationship

from app.database import Base


class Report(Base):
    """健康报告表 — 存储 AI 生成的健康报告"""
    __tablename__ = "reports"

    id: Mapped[int] = mapped_column(primary_key=True, autoincrement=True)
    user_id: Mapped[int] = mapped_column(ForeignKey("users.id"), nullable=False, index=True, comment="用户ID")

    # 报告类型
    report_type: Mapped[str] = mapped_column(
        String(20), nullable=False, default="daily",
        comment="报告类型: daily(每日), weekly(每周), monthly(每月)"
    )

    # 报告覆盖时间段
    start_date: Mapped[datetime] = mapped_column(DateTime, nullable=False, comment="数据起始日期")
    end_date: Mapped[datetime] = mapped_column(DateTime, nullable=False, comment="数据结束日期")

    # 综合健康评分 (0-100)
    health_score: Mapped[int] = mapped_column(Integer, nullable=True, comment="综合健康评分")

    # AI 生成的报告内容
    summary: Mapped[str] = mapped_column(Text, nullable=True, comment="健康综述")
    analysis: Mapped[str] = mapped_column(Text, nullable=True, comment="各项指标分析")
    suggestions: Mapped[str] = mapped_column(Text, nullable=True, comment="健康建议")
    warnings: Mapped[str] = mapped_column(Text, nullable=True, comment="异常指标预警")

    # 完整报告（Markdown 格式）
    full_report: Mapped[str] = mapped_column(Text, nullable=True, comment="完整报告")

    # 生成状态
    status: Mapped[str] = mapped_column(
        String(20), nullable=False, default="pending",
        comment="状态: pending(等待生成), generating(生成中), completed(已完成), failed(失败)"
    )

    # 生成时间
    generated_at: Mapped[datetime] = mapped_column(DateTime, nullable=True, comment="报告生成时间")
    created_at: Mapped[datetime] = mapped_column(DateTime, server_default=func.now())

    # 关联
    user = relationship("User", back_populates="reports")

    def __repr__(self) -> str:
        return f"<Report(user_id={self.user_id}, type={self.report_type})>"
