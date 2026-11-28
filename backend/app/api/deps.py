"""Who is calling. No login: the web app sends the demo user in X-User-Id."""
from fastapi import Depends, Header, HTTPException
from sqlalchemy.orm import Session

from app.db.models import User
from app.db.session import get_db


def current_user(x_user_id: str | None = Header(default=None), db: Session = Depends(get_db)) -> User | None:
    if x_user_id is None:
        return None
    user = db.get(User, x_user_id)
    if user is None:
        raise HTTPException(status_code=401, detail={"code": "unknown_user", "message": "Unknown X-User-Id"})
    return user


def require_user(user: User | None = Depends(current_user)) -> User:
    if user is None:
        raise HTTPException(status_code=401, detail={"code": "no_user", "message": "X-User-Id is required"})
    return user


def require_staff(user: User = Depends(require_user)) -> User:
    if user.role != "staff":
        raise HTTPException(status_code=403, detail={"code": "staff_only", "message": "Only staff can do this"})
    return user
