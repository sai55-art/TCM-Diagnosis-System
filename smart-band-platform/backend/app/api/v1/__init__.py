from fastapi import APIRouter

from app.api.v1 import auth, users, health_data, devices, reports, public

api_router = APIRouter()
api_router.include_router(auth.router, prefix="/auth", tags=["认证"])
api_router.include_router(users.router, prefix="/users", tags=["用户"])
api_router.include_router(devices.router, prefix="/devices", tags=["设备"])
api_router.include_router(health_data.router, prefix="/health-data", tags=["健康数据"])
api_router.include_router(reports.router, prefix="/reports", tags=["健康报告"])
api_router.include_router(public.router, prefix="/public", tags=["公开接口"])
