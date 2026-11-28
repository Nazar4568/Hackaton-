"""Rooms (docs/API.md, section 4). Endpoints are plain def, FastAPI runs them in its thread pool."""
from datetime import datetime, time, timedelta, timezone

from fastapi import APIRouter, Depends, HTTPException
from sqlalchemy import select
from sqlalchemy.orm import Session

from app.api.deps import current_user, require_staff
from app.db.models import Baseline, Booking, Room, User
from app.db.session import get_db
from app.domain import checks
from app.db.models import RoomLive
from app.domain.rooms import all_room_states, is_online, room_state
from app.domain.time import iso

router = APIRouter(prefix="/api/rooms", tags=["rooms"])


def _room_or_404(db: Session, room_id: str) -> Room:
    room = db.get(Room, room_id)
    if room is None:
        raise HTTPException(status_code=404, detail={"code": "no_room", "message": f"No room {room_id}"})
    return room


@router.get("/state")
def rooms_state(db: Session = Depends(get_db)) -> dict:
    return {"rooms": all_room_states(db)}


@router.get("/{room_id}")
def room_details(room_id: str, db: Session = Depends(get_db), user: User | None = Depends(current_user)) -> dict:
    room = _room_or_404(db, room_id)
    state = room_state(db, room)
    state.pop("id"), state.pop("type")
    out = {
        "room": {"id": room.id, "name": room.name, "floorId": room.floor_id, "type": room.type, "capacity": room.capacity},
        "state": state,
        "forecast": [],
    }
    if room.type == "bookable":
        day_start = datetime.combine(datetime.now(timezone.utc).date(), time.min, tzinfo=timezone.utc)
        rows = db.scalars(
            select(Booking)
            .where(Booking.room_id == room.id, Booking.state.in_(["scheduled", "active"]),
                   Booking.start < day_start + timedelta(days=1), Booking.end > day_start)
            .order_by(Booking.start)
        ).all()
        out["today"] = [_slot(b, user) for b in rows]
        baseline = db.get(Baseline, room.id)
        out["baselineAt"] = iso(baseline.created_at) if baseline else None
    return out


@router.post("/{room_id}/baseline", status_code=202)
def set_baseline(room_id: str, db: Session = Depends(get_db), staff: User = Depends(require_staff)) -> dict:
    room = _room_or_404(db, room_id)
    if not is_online(db.get(RoomLive, room.id)):
        raise HTTPException(status_code=409, detail={"code": "offline", "message": "The room device is offline"})
    request_id = checks.start_check(room.id, "baseline")
    return {"requestId": request_id}


def _slot(b: Booking, user: User | None) -> dict:
    mine = user is not None and b.user_id == user.id
    slot = {"start": iso(b.start), "end": iso(b.end), "mine": mine}
    if mine:
        slot["bookingId"] = b.id
    return slot
