"""Rooms (context/API.md, section 4). Endpoints are plain def, FastAPI runs them in its thread pool."""
from datetime import datetime, time, timedelta, timezone

from fastapi import APIRouter, Depends, HTTPException, Query
from sqlalchemy.orm import Session

from app.api.deps import current_user, require_staff
from app.config import get_settings
from app.db.models import Baseline, Room, RoomLive, User
from app.db.session import get_db
from app.domain import bookings, checks
from app.domain.errors import ApiError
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
        day_start = _day_start()
        rows = bookings.room_slots(db, room, day_start, day_start + timedelta(days=1))
        out["today"] = [bookings.slot_json(b, user) for b in rows]
        baseline = db.get(Baseline, room.id)
        out["baselineAt"] = iso(baseline.created_at) if baseline else None
    return out


@router.get("/{room_id}/bookings")
def room_bookings(
    room_id: str,
    from_: datetime | None = Query(default=None, alias="from"),
    to: datetime | None = None,
    db: Session = Depends(get_db),
    user: User | None = Depends(current_user),
) -> dict:
    """Taken slots for the calendar. Defaults to today (UTC)."""
    room = _room_or_404(db, room_id)
    start = _utc(from_) if from_ else _day_start()
    end = _utc(to) if to else start + timedelta(days=1)
    max_days = get_settings().calendar_max_days
    if end < start or end - start > timedelta(days=max_days):
        raise ApiError(400, "bad_range", f"from and to must be in order and at most {max_days} days apart")
    rows = bookings.room_slots(db, room, start, end) if room.type == "bookable" else []
    return {"slots": [bookings.slot_json(b, user) for b in rows]}


@router.post("/{room_id}/baseline", status_code=202)
def set_baseline(room_id: str, db: Session = Depends(get_db), staff: User = Depends(require_staff)) -> dict:
    room = _room_or_404(db, room_id)
    if not is_online(db.get(RoomLive, room.id)):
        raise HTTPException(status_code=409, detail={"code": "offline", "message": "The room device is offline"})
    request_id = checks.start_check(room.id, "baseline")
    return {"requestId": request_id}


def _day_start() -> datetime:
    return datetime.combine(datetime.now(timezone.utc).date(), time.min, tzinfo=timezone.utc)


def _utc(t: datetime) -> datetime:
    """Query times without a zone are read as UTC."""
    return t.replace(tzinfo=timezone.utc) if t.tzinfo is None else t.astimezone(timezone.utc)
