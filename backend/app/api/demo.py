"""Demo helpers. Only available with DEMO_MODE=true."""
import logging

from fastapi import APIRouter, Depends
from sqlalchemy import text, update
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import User
from app.db.session import get_db
from app.domain import lifecycle
from app.domain.errors import ApiError

log = logging.getLogger(__name__)
router = APIRouter(prefix="/api/demo", tags=["demo"])


@router.post("/reset")
def reset(db: Session = Depends(get_db)) -> dict:
    """Back to a clean start for the next recording: no bookings, checks, notifications, full scores.
    Clean baselines, rooms, users and telemetry stay."""
    if not get_settings().demo_mode:
        raise ApiError(403, "demo_only", "Only available with DEMO_MODE=true")
    db.execute(text("DELETE FROM notifications"))
    db.execute(text("DELETE FROM reliability_events"))
    db.execute(text("DELETE FROM room_checks"))
    db.execute(text("DELETE FROM bookings"))
    db.execute(update(User).values(score=get_settings().score_start))
    db.commit()
    lifecycle.device_online_all()
    log.info("demo reset")
    return {"ok": True}
