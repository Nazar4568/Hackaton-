"""Bookings (context/API.md, section 5). Endpoints are plain def, FastAPI runs them in its thread pool."""
from datetime import datetime

from fastapi import APIRouter, Depends
from pydantic import BaseModel, Field
from sqlalchemy.orm import Session

from app.api.deps import require_user
from app.db.models import User
from app.db.session import get_db
from app.domain import bookings

router = APIRouter(prefix="/api/bookings", tags=["bookings"])


class BookingIn(BaseModel):
    room_id: str = Field(alias="roomId")
    start: datetime
    end: datetime


@router.get("")
def my_bookings(mine: bool = True, past: bool = False, db: Session = Depends(get_db), user: User = Depends(require_user)) -> dict:
    # Only the caller's own bookings are listed, `mine=true` is the only supported mode.
    return {"bookings": bookings.to_json_list(db, bookings.mine(db, user, past))}


@router.post("", status_code=201)
def create_booking(body: BookingIn, db: Session = Depends(get_db), user: User = Depends(require_user)) -> dict:
    return bookings.to_json_one(db, bookings.create(db, user, body.room_id, body.start, body.end))


@router.delete("/{booking_id}")
def cancel_booking(booking_id: int, db: Session = Depends(get_db), user: User = Depends(require_user)) -> dict:
    return bookings.to_json_one(db, bookings.cancel(db, user, booking_id))


@router.post("/{booking_id}/end")
def end_booking(booking_id: int, db: Session = Depends(get_db), user: User = Depends(require_user)) -> dict:
    return bookings.to_json_one(db, bookings.end(db, user, booking_id))


@router.post("/{booking_id}/extend")
def extend_booking(booking_id: int, db: Session = Depends(get_db), user: User = Depends(require_user)) -> dict:
    return bookings.to_json_one(db, bookings.extend(db, user, booking_id))
