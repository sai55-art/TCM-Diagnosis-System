from __future__ import annotations

from sqlalchemy.orm import Session

from app.core.security import hash_password, verify_password, create_access_token
from app.models.user import User


def register_user(
    db: Session,
    username: str,
    email: str,
    password: str,
    phone: str = "",
    height: float | None = None,
    weight: float | None = None,
    age: int | None = None,
    gender: str | None = None,
    notes: str | None = None,
) -> User:
    """注册新用户"""
    hashed_pw = hash_password(password)
    user = User(
        username=username,
        email=email,
        phone=phone,
        hashed_password=hashed_pw,
        height=height,
        weight=weight,
        age=age,
        gender=gender,
        notes=notes or "",
    )
    db.add(user)
    db.commit()
    db.refresh(user)
    return user


def authenticate_user(db: Session, account: str, password: str) -> User | None:
    """验证用户登录 — 支持用户名或邮箱"""
    user = db.query(User).filter(
        (User.username == account) | (User.email == account)
    ).first()
    if user is None:
        return None
    if not verify_password(password, user.hashed_password):
        return None
    return user


def login(db: Session, account: str, password: str) -> dict | None:
    """用户登录，返回 token 和用户信息"""
    user = authenticate_user(db, account, password)
    if user is None:
        return None

    token = create_access_token(data={"sub": str(user.id)})
    return {
        "access_token": token,
        "token_type": "bearer",
        "user": user,
    }


def check_username_exists(db: Session, username: str) -> bool:
    """检查用户名是否已存在"""
    return db.query(User).filter(User.username == username).first() is not None


def check_email_exists(db: Session, email: str) -> bool:
    """检查邮箱是否已存在"""
    return db.query(User).filter(User.email == email).first() is not None
