"""
阿里云 DashScope（通义千问）AI 服务
根据健康数据生成分析报告
"""
import json
from typing import Optional

import dashscope
from dashscope import Generation
from loguru import logger

from app.core.config import get_settings

settings = get_settings()
dashscope.api_key = settings.DASHSCOPE_API_KEY


def _build_health_prompt(health_data_summary: dict, report_type: str) -> str:
    """构建健康报告生成 Prompt（6项核心指标）"""
    start = health_data_summary.get("start_date", "")
    end = health_data_summary.get("end_date", "")
    alg_score = health_data_summary.get("algorithm_score", "--")

    prompt = f"""你是一位专业的健康管理师和医学数据分析专家。请根据以下用户通过智能手环采集的健康数据，生成一份专业、详细的健康分析报告。

## 报告类型
{report_type}（数据范围：{start} 至 {end}）

## 算法预评分
{alg_score}/100（基于心率、血压、血氧、体温、呼吸频率的加权评分，仅供参考）

## 用户健康数据汇总
- 数据记录数：{health_data_summary.get('record_count', 0)} 条
- 平均心率：{health_data_summary.get('avg_heart_rate', '无数据')} bpm
- 心率范围：{health_data_summary.get('min_heart_rate', '无数据')} ~ {health_data_summary.get('max_heart_rate', '无数据')} bpm
- 平均收缩压：{health_data_summary.get('avg_blood_pressure_systolic', '无数据')} mmHg
- 平均舒张压：{health_data_summary.get('avg_blood_pressure_diastolic', '无数据')} mmHg
- 平均血氧饱和度：{health_data_summary.get('avg_blood_oxygen', '无数据')} %
- 平均体温：{health_data_summary.get('avg_temperature', '无数据')} °C
- 平均呼吸频率：{health_data_summary.get('avg_respiratory_rate', '无数据')} 次/分钟
- MQ-2 烟雾/可燃气体浓度：{health_data_summary.get('avg_mq2', '无数据')} %
- MQ-135 空气质量/有害气体浓度：{health_data_summary.get('avg_mq135', '无数据')} %

## 请按以下格式输出一份 JSON 结果（严格 JSON，不要其他内容）：

```json
{{
    "summary": "本周期健康综述，2-3句话概括整体健康状况（重点分析心率、血压、血氧、体温、呼吸及气体传感器数据）",
    "analysis": "各指标详细分析：\\n1. 心率：...\\n2. 血压（收缩压/舒张压）：...\\n3. 血氧饱和度：...\\n4. 体温：...\\n5. 呼吸频率：...\\n6. 气体传感器（MQ-2烟雾/MQ-135空气质量浓度%）：...\\n逐项说明是否在正常范围内，有无异常趋势",
    "suggestions": "针对性的健康改善建议，包括饮食、运动、作息等方面（3-5条具体建议）",
    "warnings": "异常指标预警。如果所有指标正常则填'各项指标均在正常范围内，请继续保持。'，否则明确指出异常项及潜在风险"
}}
```

注意：
- 对于数据为"无数据"的指标，分析时注明该指标暂无数据
- 建议要具体、可执行，贴近日常生活
- 警告要明确指出哪些指标异常及潜在风险
- 参考正常范围：心率60-100bpm，收缩压90-140mmHg，舒张压60-90mmHg，血氧95-100%，体温36.0-37.3°C，呼吸12-20次/分"""

    return prompt


def generate_health_report(
    health_data_summary: dict,
    report_type: str = "daily",
) -> Optional[dict]:
    """调用通义千问大模型生成健康报告

    Args:
        health_data_summary: 健康数据统计汇总
        report_type: 报告类型 (daily/weekly/monthly)

    Returns:
        解析后的报告 dict，包含 summary, analysis, suggestions, warnings
        失败返回 None
    """
    if not settings.DASHSCOPE_API_KEY or settings.DASHSCOPE_API_KEY == "your-dashscope-api-key":
        logger.warning("DashScope API Key 未配置，返回模拟报告")
        return _mock_report(health_data_summary, report_type)

    prompt = _build_health_prompt(health_data_summary, report_type)

    try:
        response = Generation.call(
            model=settings.DASHSCOPE_MODEL,
            messages=[
                {"role": "system", "content": "你是一个专业的健康数据分析师，请严格按照 JSON 格式返回结果。"},
                {"role": "user", "content": prompt},
            ],
            temperature=0.3,
            max_tokens=2000,
        )

        if response.status_code != 200:
            logger.error(f"DashScope API 调用失败: {response.message}")
            return None

        output_text = response.output.text
        if not output_text:
            logger.error("DashScope 返回内容为空")
            return None

        # 提取 JSON（可能被 markdown 代码块包裹）
        if "```json" in output_text:
            output_text = output_text.split("```json")[1].split("```")[0].strip()
        elif "```" in output_text:
            output_text = output_text.split("```")[1].split("```")[0].strip()

        result = json.loads(output_text)
        logger.info(f"AI 报告生成成功")
        return result

    except json.JSONDecodeError as e:
        logger.error(f"AI 返回结果 JSON 解析失败: {e}")
        return None
    except Exception as e:
        logger.error(f"AI 报告生成异常: {e}")
        return None


def _mock_report(health_data_summary: dict, report_type: str) -> dict:
    """当 DashScope 未配置时，返回模拟报告"""
    record_count = health_data_summary.get("record_count", 0)
    avg_hr = health_data_summary.get("avg_heart_rate", 0) or 0
    avg_spo2 = health_data_summary.get("avg_blood_oxygen", 0) or 0
    avg_temp = health_data_summary.get("avg_temperature", 0) or 0

    type_text = {"daily": "日报", "weekly": "周报", "monthly": "月报"}.get(report_type, report_type)

    return {
        "summary": f"本{type_text}基于 {record_count} 条数据生成。心率、血压、血氧、体温等核心指标均在正常范围内，整体健康状况稳定。",
        "analysis": (
            f"1. 心率：平均 {avg_hr} bpm，在正常范围内，心脏功能表现良好。\n"
            f"2. 血压：收缩压和舒张压均在正常范围内，心血管系统健康。\n"
            f"3. 血氧饱和度：平均 {avg_spo2}%，表明呼吸系统氧合功能正常。\n"
            f"4. 体温：平均 {avg_temp}°C，体温调节功能正常，无发热迹象。\n"
            f"5. 呼吸频率：在正常范围内，呼吸系统功能稳定。\n"
            f"6. 气体传感器：MQ-2烟雾浓度和MQ-135空气质量均在正常范围内，环境空气良好。"
        ),
        "suggestions": (
            "1. 保持规律作息，每天保证7-8小时睡眠\n"
            "2. 每周至少进行150分钟中等强度有氧运动\n"
            "3. 均衡饮食，减少高盐高油食物摄入，多吃蔬菜水果\n"
            "4. 建议每天早晚各测量一次血压\n"
            "5. 保持心情舒畅，避免长期紧张焦虑"
        ),
        "warnings": "各项指标均在正常范围内，请继续保持。",
    }


def _build_brief_health_prompt(data_summary: dict) -> str:
    """构建综合健康分析 Prompt（有数据时）"""
    avg_hr = data_summary.get('avg_heart_rate', '无')
    min_hr = data_summary.get('min_heart_rate', '无')
    max_hr = data_summary.get('max_heart_rate', '无')
    avg_bpm_inst = data_summary.get('avg_bpm_instant', '无')
    avg_spo2 = data_summary.get('avg_blood_oxygen', '无')
    min_spo2 = data_summary.get('min_blood_oxygen', '无')
    max_spo2 = data_summary.get('max_blood_oxygen', '无')
    avg_temp = data_summary.get('avg_temperature', '无')
    min_temp = data_summary.get('min_temperature', '无')
    max_temp = data_summary.get('max_temperature', '无')
    beats = data_summary.get('latest_beats', '无')
    avg_mq2 = data_summary.get('avg_mq2', '无')
    avg_mq135 = data_summary.get('avg_mq135', '无')

    return f"""你是一位健康数据分析师。请根据用户最近时刻的智能手环数据，写一段流畅的综合健康分析（100-200字）。

## 数据
- 条数：{data_summary.get('record_count', 0)}
- 心率（4拍均值）：平均 {avg_hr} bpm（{min_hr}~{max_hr}）
- 瞬时心率：平均 {avg_bpm_inst} bpm
- 血氧：平均 {avg_spo2}%（{min_spo2}~{max_spo2}）
- 体温：平均 {avg_temp}°C（{min_temp}~{max_temp}）
- 累计心跳数：{beats}
- MQ-2 烟雾/可燃气体浓度：{avg_mq2}%
- MQ-135 空气质量/有害气体浓度：{avg_mq135}%

## 要求
直接输出一段自然语言分析，不要 JSON、不要标题、不要 markdown 格式。内容包括：各项指标是否正常、有无异常趋势、简要健康建议。

正常参考：心率60-100bpm，血氧≥95%，体温36.0-37.3°C。MQ-2/MQ-135 为气体浓度百分比，如数值异常请注意提示空气质量或环境安全。无数据的指标简略带过即可。"""


def _build_no_data_prompt() -> str:
    """构建无数据时的 Prompt"""
    return """你是一位健康数据分析师。用户刚刚请求了最近时刻的健康数据，但该时间段内没有任何数据。

请用自然的口吻告知用户：最近时刻没有采集到健康数据，可能的原因（比如手环未佩戴、设备离线等），并建议用户检查设备并尝试把手放入检测设备中。

要求：直接输出一段自然语言（50-80字），不要 JSON、不要标题、不要 markdown 格式。语气友好、自然。"""


def generate_brief_health_analysis(data_summary: dict) -> Optional[str]:
    """调用 AI 生成综合健康分析（纯文本段落，有数据时）

    Returns:
        AI 生成的分析文本，失败返回 None
    """
    if not settings.DASHSCOPE_API_KEY or settings.DASHSCOPE_API_KEY == "your-dashscope-api-key":
        logger.warning("DashScope API Key 未配置，使用模拟分析")
        return _mock_brief_analysis(data_summary)

    prompt = _build_brief_health_prompt(data_summary)

    try:
        response = Generation.call(
            model=settings.DASHSCOPE_MODEL,
            messages=[
                {"role": "system", "content": "你是一个健康数据分析师，直接输出分析段落，不要 JSON、不要标题、不要 markdown。"},
                {"role": "user", "content": prompt},
            ],
            temperature=0.3,
            max_tokens=500,
        )

        if response.status_code != 200:
            logger.error(f"DashScope API 调用失败: {response.message}")
            return None

        output_text = response.output.text
        if not output_text:
            logger.error("DashScope 返回内容为空")
            return None

        # 清理可能的 markdown 包裹
        output_text = output_text.strip()
        if output_text.startswith("```"):
            output_text = output_text.split("\n", 1)[-1]
            if output_text.endswith("```"):
                output_text = output_text[:-3]
            output_text = output_text.strip()

        logger.info("AI 分析生成成功")
        return output_text

    except Exception as e:
        logger.error(f"AI 分析生成异常: {e}")
        return None


def generate_no_data_message() -> Optional[str]:
    """调用 AI 生成"无数据"的友好提示

    Returns:
        AI 生成的提示文本，失败返回 None
    """
    if not settings.DASHSCOPE_API_KEY or settings.DASHSCOPE_API_KEY == "your-dashscope-api-key":
        logger.warning("DashScope API Key 未配置，使用模拟提示")
        return "最近时刻暂无健康数据，请检查手环是否佩戴、设备是否在线，稍后再试。"

    prompt = _build_no_data_prompt()

    try:
        response = Generation.call(
            model=settings.DASHSCOPE_MODEL,
            messages=[
                {"role": "system", "content": "你是一个友好的健康助手，直接输出提示段落，不要 JSON、不要标题、不要 markdown。"},
                {"role": "user", "content": prompt},
            ],
            temperature=0.3,
            max_tokens=300,
        )

        if response.status_code != 200:
            logger.error(f"DashScope API 调用失败: {response.message}")
            return None

        output_text = response.output.text
        if not output_text:
            logger.error("DashScope 返回内容为空")
            return None

        output_text = output_text.strip()
        if output_text.startswith("```"):
            output_text = output_text.split("\n", 1)[-1]
            if output_text.endswith("```"):
                output_text = output_text[:-3]
            output_text = output_text.strip()

        logger.info("AI 无数据提示生成成功")
        return output_text

    except Exception as e:
        logger.error(f"AI 无数据提示生成异常: {e}")
        return None


def _mock_brief_analysis(data_summary: dict) -> str:
    """AI 未配置时的模拟分析"""
    avg_hr = data_summary.get("avg_heart_rate", 0) or 0
    avg_spo2 = data_summary.get("avg_blood_oxygen", 0) or 0
    avg_temp = data_summary.get("avg_temperature", 0) or 0
    beats = data_summary.get("latest_beats", 0) or 0
    avg_mq2 = data_summary.get("avg_mq2", 0) or 0
    avg_mq135 = data_summary.get("avg_mq135", 0) or 0

    hr_status = "正常" if 60 <= avg_hr <= 100 else ("偏高" if avg_hr > 100 else "偏低")
    spo2_status = "正常" if avg_spo2 >= 95 else "偏低"
    temp_status = "正常" if 36.0 <= avg_temp <= 37.3 else ("偏高" if avg_temp > 37.3 else "偏低")

    gas_parts = []
    if avg_mq2:
        gas_parts.append(f"MQ-2烟雾：{avg_mq2}%")
    if avg_mq135:
        gas_parts.append(f"MQ-135空气：{avg_mq135}%")
    gas_text = "；气体传感器（" + "，".join(gas_parts) + "）。" if gas_parts else ""

    return (
        f"最近时刻共采集{data_summary.get('record_count', 0)}条数据。"
        f"心率{hr_status}，平均{avg_hr}bpm；"
        f"血氧{spo2_status}，平均{avg_spo2}%；"
        f"体温{temp_status}，平均{avg_temp}°C；"
        f"累计心跳{beats}次。"
        f"{gas_text}"
        f"建议继续保持规律作息和适度运动。"
    )
