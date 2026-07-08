from sqlalchemy import create_engine
from sqlalchemy.orm import DeclarativeBase, sessionmaker

from app.core.config import get_settings

settings = get_settings()

# 创建数据库引擎
# SQLite 需要 check_same_thread=False，MySQL/PostgreSQL 不需要
if "sqlite" in settings.DATABASE_URL:
    engine = create_engine(
        settings.DATABASE_URL,
        connect_args={"check_same_thread": False},
        echo=settings.DEBUG,
    )
else:
    engine = create_engine(
        settings.DATABASE_URL,
        pool_size=10,
        max_overflow=20,
        echo=settings.DEBUG,
    )

# 创建 Session 工厂
SessionLocal = sessionmaker(autocommit=False, autoflush=False, bind=engine)


class Base(DeclarativeBase):
    """SQLAlchemy 声明式基类"""
    pass


def get_db():
    """FastAPI 依赖注入：获取数据库会话"""
    db = SessionLocal()
    try:
        yield db
    finally:
        db.close()


def init_db():
    """初始化数据库，创建所有表"""
    Base.metadata.create_all(bind=engine)

    # SQLite 不支持 ALTER COLUMN，已有表的新列需要手动迁移
    if "sqlite" in settings.DATABASE_URL:
        from sqlalchemy import text, inspect
        conn = engine.connect()
        inspector = inspect(engine)

        # users 表迁移
        existing = {c["name"] for c in inspector.get_columns("users")}
        new_columns = {
            "height": "FLOAT",
            "weight": "FLOAT",
            "age": "INTEGER",
            "gender": "VARCHAR(10)",
            "notes": "TEXT",
        }
        for col_name, col_type in new_columns.items():
            if col_name not in existing:
                conn.execute(text(f"ALTER TABLE users ADD COLUMN {col_name} {col_type}"))

        # health_data 表迁移（ESP32 新字段）
        hd_existing = {c["name"] for c in inspector.get_columns("health_data")}
        hd_new_columns = {
            "bpm_instant": "FLOAT",
            "beats": "INTEGER",
            "finger": "INTEGER",
            "mq2": "FLOAT",
            "mq135": "FLOAT",
        }
        for col_name, col_type in hd_new_columns.items():
            if col_name not in hd_existing:
                conn.execute(text(f"ALTER TABLE health_data ADD COLUMN {col_name} {col_type}"))

        conn.commit()
        conn.close()
