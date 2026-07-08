"""
日志系统配置 — 基于 loguru

特性:
  - 控制台彩色输出（开发友好）
  - 按日期 + 级别分类写入文件
  - 自动轮转（10MB / 保留30天）
  - 请求日志中间件
"""
import sys
import os
from pathlib import Path

from loguru import logger

# 日志目录（项目根目录/logs）
LOG_DIR = Path(__file__).resolve().parent.parent.parent / "logs"

# 日志格式
CONSOLE_FORMAT = (
    "<green>{time:HH:mm:ss}</green> | "
    "<level>{level: <8}</level> | "
    "<cyan>{name}</cyan>:<cyan>{function}</cyan>:<cyan>{line}</cyan> | "
    "<level>{message}</level>"
)

FILE_FORMAT = (
    "{time:YYYY-MM-DD HH:mm:ss.SSS} | {level: <8} | {name}:{function}:{line} | {message}"
)


def setup_logging():
    """初始化日志系统"""

    # 移除默认 handler
    logger.remove()

    # 1. 控制台输出（彩色 + 开发友好）
    logger.add(
        sys.stderr,
        format=CONSOLE_FORMAT,
        level="DEBUG",
        colorize=True,
        backtrace=True,
        diagnose=True,
    )

    # 2. 全量日志文件（DEBUG 及以上）
    logger.add(
        LOG_DIR / "app.log",
        format=FILE_FORMAT,
        level="DEBUG",
        rotation="10 MB",
        retention="30 days",
        compression="zip",
        encoding="utf-8",
        enqueue=True,  # 多线程安全
    )

    # 3. 错误日志单独文件
    logger.add(
        LOG_DIR / "error.log",
        format=FILE_FORMAT,
        level="ERROR",
        rotation="10 MB",
        retention="90 days",
        compression="zip",
        encoding="utf-8",
        enqueue=True,
    )

    # 4. ESP32 传感器数据日志
    logger.add(
        LOG_DIR / "sensor.log",
        format="{time:YYYY-MM-DD HH:mm:ss} | {message}",
        level="INFO",
        rotation="10 MB",
        retention="30 days",
        compression="zip",
        encoding="utf-8",
        enqueue=True,
        filter=lambda record: record["extra"].get("sensor", False),
    )

    # 5. API 请求日志
    logger.add(
        LOG_DIR / "access.log",
        format="{time:YYYY-MM-DD HH:mm:ss} | {extra[method]: <6} | {extra[path]} | {extra[status]} | {extra[duration]:.0f}ms",
        level="INFO",
        rotation="10 MB",
        retention="30 days",
        encoding="utf-8",
        enqueue=True,
        filter=lambda record: record["extra"].get("access", False),
    )

    logger.info("=" * 50)
    logger.info("Log system initialized")
    logger.info(f"  Log directory: {LOG_DIR}")
    logger.info(f"  Console:  DEBUG+")
    logger.info(f"  Files:    app.log (all), error.log (errors), sensor.log (ESP32), access.log (API)")
    logger.info("=" * 50)

    return logger


# 创建 sensor 专用 logger
sensor_logger = logger.bind(sensor=True)

# 创建 access 专用 logger
access_logger = logger.bind(access=True)
