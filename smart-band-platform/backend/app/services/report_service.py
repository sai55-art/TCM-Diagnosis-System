"""
健康报告服务 — 算法评分 + AI 详细报告
"""
from datetime import datetime
from typing import Optional

from sqlalchemy.orm import Session
from loguru import logger

from app.models.report import Report
from app.services.ai_service import generate_health_report
from app.services.health_data_service import get_health_data_stats


# ============================================================
# 健康评分算法
# 心率:25%  收缩压:20%  舒张压:20%  血氧:20%  体温:10%  呼吸:5%
# ============================================================

def _score_heart_rate(avg_hr: Optional[float]) -> float:
    if avg_hr is None:
        return 50
    if 60 <= avg_hr <= 80:
        return 100
    elif 80 < avg_hr <= 100:
        return 85
    elif 50 <= avg_hr < 60:
        return 75
    elif 100 < avg_hr <= 120:
        return 60
    elif avg_hr < 50 or avg_hr > 120:
        return 30
    return 60


def _score_systolic_bp(avg_sys: Optional[float]) -> float:
    if avg_sys is None:
        return 50
    if 100 <= avg_sys <= 130:
        return 100
    elif 90 <= avg_sys < 100 or 130 < avg_sys <= 140:
        return 85
    elif 140 < avg_sys <= 160:
        return 60
    elif avg_sys < 90 or avg_sys > 160:
        return 30
    return 60


def _score_diastolic_bp(avg_dia: Optional[float]) -> float:
    if avg_dia is None:
        return 50
    if 60 <= avg_dia <= 85:
        return 100
    elif 85 < avg_dia <= 90:
        return 85
    elif 90 < avg_dia <= 100:
        return 60
    elif avg_dia < 60 or avg_dia > 100:
        return 30
    return 60


def _score_blood_oxygen(avg_o2: Optional[float]) -> float:
    if avg_o2 is None:
        return 50
    if avg_o2 >= 97:
        return 100
    elif 94 <= avg_o2 < 97:
        return 85
    elif 90 <= avg_o2 < 94:
        return 60
    else:
        return 30


def _score_temperature(avg_temp: Optional[float]) -> float:
    if avg_temp is None:
        return 50
    if 36.1 <= avg_temp <= 37.2:
        return 100
    elif 37.2 < avg_temp <= 38.0 or 35.5 <= avg_temp < 36.1:
        return 75
    elif 38.0 < avg_temp <= 39.0:
        return 50
    else:
        return 30


def _score_respiratory_rate(avg_rr: Optional[float]) -> float:
    if avg_rr is None:
        return 50
    if 12 <= avg_rr <= 18:
        return 100
    elif 18 < avg_rr <= 24:
        return 80
    elif avg_rr < 12 or avg_rr > 24:
        return 50
    return 60


def calculate_health_score(stats) -> tuple[int, dict]:
    """综合计算健康评分 (0-100)"""
    details = {
        "heart_rate": _score_heart_rate(stats.avg_heart_rate),
        "systolic_bp": _score_systolic_bp(stats.avg_blood_pressure_systolic),
        "diastolic_bp": _score_diastolic_bp(stats.avg_blood_pressure_diastolic),
        "blood_oxygen": _score_blood_oxygen(stats.avg_blood_oxygen),
        "temperature": _score_temperature(stats.avg_temperature),
        "respiratory_rate": _score_respiratory_rate(stats.avg_respiratory_rate),
    }

    weights = {
        "heart_rate": 0.25,
        "systolic_bp": 0.20,
        "diastolic_bp": 0.20,
        "blood_oxygen": 0.20,
        "temperature": 0.10,
        "respiratory_rate": 0.05,
    }

    total = sum(details[k] * weights[k] for k in details)
    return round(total), details


def create_report(
    db: Session,
    user_id: int,
    report_type: str,
    start_date: datetime,
    end_date: datetime,
) -> Report:
    """创建健康报告（算法评分 + AI 详细分析）

    流程：
    1. 创建 pending 报告记录
    2. 查询健康数据统计
    3. 算法计算健康评分
    4. 调用 AI 生成详细分析
    5. 更新报告记录
    """
    # 1. 创建报告记录
    report = Report(
        user_id=user_id,
        report_type=report_type,
        start_date=start_date,
        end_date=end_date,
        status="generating",
    )
    db.add(report)
    db.commit()
    db.refresh(report)

    try:
        # 2. 获取健康数据统计
        stats = get_health_data_stats(db, user_id, start_date, end_date)

        if stats.record_count == 0:
            report.status = "completed"
            report.summary = "该时间段内暂无健康数据，无法生成报告。"
            report.health_score = 0
            db.commit()
            db.refresh(report)
            return report

        # 3. 算法计算健康评分
        score, details = calculate_health_score(stats)

        # 4. 调用 AI 生成详细分析
        stats_dict = {
            "start_date": start_date.strftime("%Y-%m-%d"),
            "end_date": end_date.strftime("%Y-%m-%d"),
            "record_count": stats.record_count,
            "avg_heart_rate": stats.avg_heart_rate,
            "max_heart_rate": stats.max_heart_rate,
            "min_heart_rate": stats.min_heart_rate,
            "avg_blood_pressure_systolic": stats.avg_blood_pressure_systolic,
            "avg_blood_pressure_diastolic": stats.avg_blood_pressure_diastolic,
            "avg_blood_oxygen": stats.avg_blood_oxygen,
            "avg_temperature": stats.avg_temperature,
            "avg_respiratory_rate": stats.avg_respiratory_rate,
            "avg_mq2": stats.avg_mq2,
            "avg_mq135": stats.avg_mq135,
            "algorithm_score": score,
            "score_details": details,
        }

        ai_result = generate_health_report(stats_dict, report_type)

        if ai_result is None:
            report.status = "failed"
            report.health_score = score
            db.commit()
            db.refresh(report)
            return report

        # 5. 更新报告内容（AI 可能返回列表，统一转为字符串）
        def _to_str(val):
            if val is None:
                return ""
            if isinstance(val, list):
                return "\n".join(f"{i+1}. {item}" for i, item in enumerate(val))
            return str(val)

        report.health_score = score
        report.summary = _to_str(ai_result.get("summary", ""))
        report.analysis = _to_str(ai_result.get("analysis", ""))
        report.suggestions = _to_str(ai_result.get("suggestions", ""))
        report.warnings = _to_str(ai_result.get("warnings", ""))

        type_text = {"daily": "日报", "weekly": "周报", "monthly": "月报"}.get(report_type, report_type)
        report.full_report = f"""# 智能手环健康报告

**报告类型**：{type_text}
**时间范围**：{start_date.strftime('%Y-%m-%d')} 至 {end_date.strftime('%Y-%m-%d')}
**数据条数**：{stats.record_count} 条
**综合评分**：{score}/100

---

## 算法评分详情

| 指标 | 平均值 | 单项评分 | 权重 |
|------|--------|----------|------|
| 心率 | {stats.avg_heart_rate or '--'} bpm | {details['heart_rate']}/100 | 25% |
| 收缩压 | {stats.avg_blood_pressure_systolic or '--'} mmHg | {details['systolic_bp']}/100 | 20% |
| 舒张压 | {stats.avg_blood_pressure_diastolic or '--'} mmHg | {details['diastolic_bp']}/100 | 20% |
| 血氧 | {stats.avg_blood_oxygen or '--'}% | {details['blood_oxygen']}/100 | 20% |
| 体温 | {stats.avg_temperature or '--'}°C | {details['temperature']}/100 | 10% |
| 呼吸频率 | {stats.avg_respiratory_rate or '--'} 次/分 | {details['respiratory_rate']}/100 | 5% |
| MQ-2 烟雾 | {stats.avg_mq2 or '--'}% | -- | -- |
| MQ-135 空气 | {stats.avg_mq135 or '--'}% | -- | -- |

---

## AI 健康综述

{report.summary}

---

## AI 指标分析

{report.analysis}

---

## AI 异常预警

{report.warnings}

---

## AI 健康建议

{report.suggestions}

---

*本报告由算法评分 + AI 大模型联合生成，仅供参考，不构成医疗建议。如有身体不适，请及时就医。*
"""

        report.status = "completed"
        report.generated_at = datetime.now()
        db.commit()
        db.refresh(report)
        logger.info(f"报告生成完成: user_id={user_id}, report_id={report.id}, score={score}")
        return report

    except Exception as e:
        logger.error(f"报告生成失败: {e}")
        report.status = "failed"
        db.commit()
        db.refresh(report)
        return report


def get_user_reports(
    db: Session,
    user_id: int,
    report_type: Optional[str] = None,
    limit: int = 20,
) -> list[Report]:
    query = db.query(Report).filter(Report.user_id == user_id)
    if report_type:
        query = query.filter(Report.report_type == report_type)
    return query.order_by(Report.created_at.desc()).limit(limit).all()


def get_report_detail(db: Session, report_id: int, user_id: int) -> Optional[Report]:
    return db.query(Report).filter(
        Report.id == report_id,
        Report.user_id == user_id,
    ).first()


def delete_report(db: Session, report_id: int, user_id: int) -> bool:
    report = db.query(Report).filter(
        Report.id == report_id,
        Report.user_id == user_id,
    ).first()
    if report is None:
        return False
    db.delete(report)
    db.commit()
    return True


def report_type_text(report_type: str) -> str:
    mapping = {"daily": "日报", "weekly": "周报", "monthly": "月报"}
    return mapping.get(report_type, report_type)


# ============================================================
# 综合健康简报（纯统计算法，无 AI 调用）
# ============================================================

def _calc_trend(values: list, tolerance: float = 0.05) -> str:
    """简单趋势判定：对比前后半段均值"""
    if len(values) < 2:
        return "stable"
    mid = len(values) // 2
    first_avg = sum(values[:mid]) / len(values[:mid])
    second_avg = sum(values[mid:]) / len(values[mid:])
    diff_ratio = (second_avg - first_avg) / max(first_avg, 1)
    if abs(diff_ratio) <= tolerance:
        return "stable"
    elif abs(diff_ratio) > tolerance * 3:
        return "fluctuating"
    return "rising" if diff_ratio > 0 else "falling"


def _trend_text_cn(trend: str) -> str:
    mapping = {
        "stable": "保持稳定",
        "rising": "呈上升趋势",
        "falling": "呈下降趋势",
        "fluctuating": "波动较大",
    }
    return mapping.get(trend, trend)


def generate_brief_health_report(
    db: Session,
    user_id: int,
) -> Report:
    """生成综合健康简报（AI 分析，存入 reports 表）

    自动取最近 2 分钟健康数据，汇总统计后调用 AI 做简短综合分析。
    即使没有数据也会调用 AI 生成友好提示，确保每次请求都有返回。
    写入 reports 表（report_type="brief_health"），返回 Report 对象。
    """
    from datetime import timedelta

    from app.models.health_data import HealthData
    from app.services.ai_service import generate_brief_health_analysis, generate_no_data_message

    # 自动计算时间范围：往前推 2 分钟（使用 UTC，与数据库 func.now() 一致）
    now = datetime.utcnow()
    start_date = now - timedelta(minutes=2)
    end_date = now

    # 查询数据
    all_records = (
        db.query(HealthData)
        .filter(
            HealthData.user_id == user_id,
            HealthData.finger == True,
            HealthData.created_at >= start_date,
            HealthData.created_at <= end_date,
        )
        .order_by(HealthData.recorded_at.asc())
        .all()
    )

    total = len(all_records)

    # 创建报告记录
    report = Report(
        user_id=user_id,
        report_type="brief_health",
        start_date=start_date,
        end_date=end_date,
        status="generating",
    )
    db.add(report)
    db.commit()
    db.refresh(report)

    # ========== 无数据：调用 AI 生成友好提示 ==========
    if total == 0:
        logger.info(f"综合健康简报：用户 {user_id} 最近2分钟内无数据，调用 AI 生成提示")

        ai_msg = generate_no_data_message()

        if ai_msg is None:
            ai_msg = "最近时刻暂无健康数据，请检查手环是否佩戴、设备是否在线，稍后再试。"

        report.summary = ai_msg
        report.full_report = ai_msg
        report.status = "completed"
        report.generated_at = datetime.now()
        db.commit()
        db.refresh(report)

        logger.info(f"综合健康简报（无数据）生成完成: user_id={user_id}, report_id={report.id}")
        return report

    # ========== 有数据：汇总统计 ==========
    hr_records = [r for r in all_records if r.heart_rate is not None]
    bpm_inst_records = [r for r in all_records if r.bpm_instant is not None]
    spo2_records = [r for r in all_records if r.blood_oxygen is not None]
    temp_records = [r for r in all_records if r.temperature is not None]
    beats_values = [r.beats for r in all_records if r.beats is not None]
    mq2_records = [r for r in all_records if r.mq2 is not None]
    mq135_records = [r for r in all_records if r.mq135 is not None]

    def _avg(vals):
        return round(sum(vals) / len(vals), 1) if vals else None

    data_summary = {
        "record_count": total,
        "avg_heart_rate": _avg([r.heart_rate for r in hr_records]),
        "max_heart_rate": max([r.heart_rate for r in hr_records]) if hr_records else None,
        "min_heart_rate": min([r.heart_rate for r in hr_records]) if hr_records else None,
        "avg_bpm_instant": _avg([r.bpm_instant for r in bpm_inst_records]),
        "avg_blood_oxygen": _avg([r.blood_oxygen for r in spo2_records]),
        "max_blood_oxygen": round(max([r.blood_oxygen for r in spo2_records]), 1) if spo2_records else None,
        "min_blood_oxygen": round(min([r.blood_oxygen for r in spo2_records]), 1) if spo2_records else None,
        "avg_temperature": _avg([r.temperature for r in temp_records]),
        "max_temperature": round(max([r.temperature for r in temp_records]), 1) if temp_records else None,
        "min_temperature": round(min([r.temperature for r in temp_records]), 1) if temp_records else None,
        "latest_beats": max(beats_values) if beats_values else None,
        "avg_mq2": _avg([r.mq2 for r in mq2_records]),
        "avg_mq135": _avg([r.mq135 for r in mq135_records]),
    }

    # ========== 调用 AI 分析 ==========
    ai_analysis = generate_brief_health_analysis(data_summary)

    if ai_analysis is None:
        report.status = "failed"
        report.summary = "AI 分析失败，请稍后重试。"
        report.full_report = "AI 分析生成失败，请稍后重试。"
        db.commit()
        db.refresh(report)
        return report

    # ========== 组装纯文本报告 ==========
    report.summary = ai_analysis
    report.full_report = ai_analysis
    report.status = "completed"
    report.generated_at = datetime.now()
    db.commit()
    db.refresh(report)

    logger.info(f"综合健康简报（AI）生成完成: user_id={user_id}, report_id={report.id}")
    return report
