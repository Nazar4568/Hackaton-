"""Reliability score (context/API.md, section 7a). Soft and private.

Every user starts with the same score. Each finished booking changes it once, by its outcome.
Room checks (error or skipped) never change it.
"""
from sqlalchemy import select
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import Booking, ReliabilityEvent, User
from app.domain.time import now

# How the outcome reads in a notification.
OUTCOME_TEXT = {
    "on_time": "on time",
    "left_early": "leaving early",
    "overstay": "staying after the end",
    "no_show": "not showing up",
}


def delta_for(outcome: str) -> int:
    s = get_settings()
    return {
        "on_time": s.score_on_time,
        "left_early": s.score_left_early,
        "overstay": s.score_overstay,
        "no_show": s.score_no_show,
    }.get(outcome, 0)


def set_outcome(db: Session, b: Booking, outcome: str, score: bool = True) -> int:
    """Set the booking outcome and change the booker's score once. Returns the points actually applied.
    score=False sets the outcome without touching the score."""
    b.outcome = outcome
    if not score:
        return 0
    if db.scalar(select(ReliabilityEvent.id).where(ReliabilityEvent.booking_id == b.id)) is not None:
        return 0
    s = get_settings()
    user = db.get(User, b.user_id)
    if user is None:
        return 0
    new = max(0, min(s.score_max, user.score + delta_for(outcome)))
    applied = new - user.score
    user.score = new
    db.add(ReliabilityEvent(user_id=user.id, booking_id=b.id, outcome=outcome, delta=applied, created_at=now()))
    return applied


def lost_points(db: Session, booking_id: int) -> tuple[int, str] | None:
    """Points taken for this booking and the outcome, or None if nothing was taken."""
    e = db.scalar(select(ReliabilityEvent).where(ReliabilityEvent.booking_id == booking_id))
    if e is None or e.delta >= 0:
        return None
    return e.delta, e.outcome


def penalty_note(delta: int, outcome: str) -> str:
    return f" Reliability score {delta} for {OUTCOME_TEXT.get(outcome, outcome)}."
