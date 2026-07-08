from datetime import datetime
from typing import Optional
from pydantic import BaseModel, EmailStr, Field


class UserRegister(BaseModel):
    """用户注册"""
    username: str = Field(..., min_length=2, max_length=50, description="用户名")
    email: EmailStr = Field(..., description="邮箱")
    phone: Optional[str] = Field(None, max_length=20, description="手机号")
    password: str = Field(..., min_length=6, max_length=50, description="密码")
    # 用户画像（选填）
    height: Optional[float] = Field(None, ge=0, le=300, description="身高(cm)")
    weight: Optional[float] = Field(None, ge=0, le=500, description="体重(kg)")
    age: Optional[int] = Field(None, ge=0, le=200, description="年龄")
    gender: Optional[str] = Field(None, description="性别")
    notes: Optional[str] = Field(None, max_length=2000, description="备注: 疾病、注意事项等")


class UserLogin(BaseModel):
    """用户登录 — 支持用户名或邮箱登录"""
    account: str = Field(..., description="用户名或邮箱")
    password: str = Field(..., description="密码")


class UserUpdate(BaseModel):
    """更新用户信息"""
    email: Optional[EmailStr] = None
    phone: Optional[str] = Field(None, max_length=20)
    avatar: Optional[str] = None
    height: Optional[float] = Field(None, ge=0, le=300, description="身高(cm)")
    weight: Optional[float] = Field(None, ge=0, le=500, description="体重(kg)")
    age: Optional[int] = Field(None, ge=0, le=200, description="年龄")
    gender: Optional[str] = Field(None, description="性别")
    notes: Optional[str] = Field(None, max_length=2000, description="备注: 疾病、注意事项等")


class UserPasswordChange(BaseModel):
    """修改密码"""
    old_password: str = Field(..., description="旧密码")
    new_password: str = Field(..., min_length=6, max_length=50, description="新密码")


class UserResponse(BaseModel):
    """用户信息响应"""
    id: int
    username: str
    email: str
    phone: str
    avatar: str
    # 用户画像
    height: Optional[float] = None
    weight: Optional[float] = None
    age: Optional[int] = None
    gender: Optional[str] = None
    notes: Optional[str] = None
    is_active: bool
    created_at: datetime

    class Config:
        from_attributes = True


class TokenResponse(BaseModel):
    """登录响应"""
    access_token: str
    token_type: str = "bearer"
    user: UserResponse


class MessageResponse(BaseModel):
    """通用消息响应"""
    message: str
