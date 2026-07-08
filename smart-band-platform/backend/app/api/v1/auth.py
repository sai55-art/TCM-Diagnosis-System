from fastapi import APIRouter, Depends, HTTPException, status
from sqlalchemy.orm import Session

from app.database import get_db
from app.schemas.user import UserRegister, UserLogin, TokenResponse, MessageResponse
from app.services import auth_service

router = APIRouter()


@router.post("/register", response_model=TokenResponse, summary="用户注册")
def register(data: UserRegister, db: Session = Depends(get_db)):
    """注册新用户，注册成功后自动登录返回 Token"""
    # 检查用户名
    if auth_service.check_username_exists(db, data.username):
        raise HTTPException(
            status_code=status.HTTP_409_CONFLICT,
            detail="用户名已被注册",
        )

    # 检查邮箱
    if auth_service.check_email_exists(db, data.email):
        raise HTTPException(
            status_code=status.HTTP_409_CONFLICT,
            detail="邮箱已被注册",
        )

    # 注册用户
    user = auth_service.register_user(
        db,
        username=data.username,
        email=data.email,
        password=data.password,
        phone=data.phone or "",
        height=data.height,
        weight=data.weight,
        age=data.age,
        gender=data.gender,
        notes=data.notes,
    )

    # 直接登录
    result = auth_service.login(db, data.username, data.password)
    return result


@router.post("/login", response_model=TokenResponse, summary="用户登录")
def login(data: UserLogin, db: Session = Depends(get_db)):
    """用户名或邮箱 + 密码登录"""
    result = auth_service.login(db, data.account, data.password)
    if result is None:
        raise HTTPException(
            status_code=status.HTTP_401_UNAUTHORIZED,
            detail="账号或密码错误",
        )
    return result
