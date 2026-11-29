"""Room state as the web app sees it (docs/API.md, section 3). Computed on every request."""
from datetime import timedelta

from sqlalchemy import select
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import Booking, Room, RoomCheck, RoomLive
from app.domain.time import iso, now


def busy_level(people: int | None, capacity: int) -> int:
    """0 empty, 1 a few, 2 about half, 3 full."""
    if not people:
        return 0
    share = people / max(capacity, 1)
    if share <= 1 / 3:
        return 1
    if share <= 2 / 3:
        return 2
    return 3


def is_online(live: RoomLive | None) -> bool:
    if live is None or live.last_seen_at is None or live.device_state == "offline":
        return False
    return now() - live.last_seen_at <= timedelta(seconds=get_settings().online_timeout_s)


def bookable_status(db: Session, room: Room, live: RoomLive | None) -> str:
    if not is_online(live):
        return "offline"
    t = now()
    checking = db.scalar(
        select(RoomCheck.request_id).where(
            RoomCheck.room_id == room.id, RoomCheck.kind == "check", RoomCheck.state.in_(["sent", "queued"])
        )
    )
    if checking:
        return "checking"
    active = db.scalar(
        select(Booking.id).where(
            Booking.room_id == room.id, Booking.state == "active", Booking.start <= t, Booking.end > t
        )
    )
    if active is not None:
        return "in_use" if (live.people or 0) > 0 else "booked"
    # A booking ended and its room check waits for an empty room.
    waiting = db.scalar(select(Booking.id).where(Booking.room_id == room.id, Booking.check_status.in_(["pending", "running"])))
    return "checking" if waiting else "free"


def room_state(db: Session, room: Room) -> dict:
    live = db.get(RoomLive, room.id)
    base = {
        "id": room.id,
        "type": room.type,
        "online": is_online(live),
        "noise": live.noise if live else None,
        "updatedAt": iso(live.last_seen_at) if live else None,
    }
    if room.type == "open":
        people = live.people if live else None
        return base | {"people": people, "busy": busy_level(people, room.capacity)}
    occupied = bool(live and live.people)
    return base | {"occupied": occupied, "status": bookable_status(db, room, live)}


def all_room_states(db: Session) -> list[dict]:
    rooms = db.scalars(select(Room).order_by(Room.id)).all()
    return [room_state(db, r) for r in rooms]
