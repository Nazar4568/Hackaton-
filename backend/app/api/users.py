from fastapi import APIRouter, Depends
from sqlalchemy import select
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import User
from app.db.session import get_db

router = APIRouter(prefix="/api", tags=["users"])


@router.get("/users")
def users(db: Session = Depends(get_db)) -> dict:
    rows = db.scalars(select(User).order_by(User.role, User.name)).all()
    return {"users": [{"id": u.id, "name": u.name, "role": u.role, "score": u.score} for u in rows]}


@router.get("/health")
def health() -> dict:
    return {"ok": True, "demoMode": get_settings().demo_mode}
