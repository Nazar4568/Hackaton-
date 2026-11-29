"""Bookings (context/API.md, section 5).

The database refuses overlapping bookings (constraint bookings_no_overlap), so a taken
slot is detected by catching that error, not by checking first.
"""
from datetime import datetime, timedelta, timezone

from sqlalchemy import or_, select
from sqlalchemy.exc import IntegrityError
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import Booking, ReliabilityEvent, Room, User
from app.domain.errors import ApiError
from app.domain.reliability import set_outcome
from app.domain.time import iso, now

# States that hold a slot. Same list as in the database constraint.
HOLDING = ("scheduled", "active")
OVERLAP_CONSTRAINT = "bookings_no_overlap"
EXCLUSION_VIOLATION = "23P01"


FINISHED = ("completed", "no_show", "cancelled")


def to_json(b: Booking, score_delta: int | None = None) -> dict:
    """score_delta: reliability points this booking changed, null while the outcome is not set."""
    return {
        "id": b.id, "roomId": b.room_id, "userId": b.user_id,
        "start": iso(b.start), "end": iso(b.end), "state": b.state,
        "checkInAt": iso(b.check_in_at), "endedAt": iso(b.ended_at), "outcome": b.outcome,
        "checkStatus": b.check_status,
        "scoreDelta": score_delta,
    }


def score_deltas(db: Session, booking_ids: list[int]) -> dict[int, int]:
    if not booking_ids:
        return {}
    rows = db.execute(select(ReliabilityEvent.booking_id, ReliabilityEvent.delta).where(ReliabilityEvent.booking_id.in_(booking_ids)))
    return {booking_id: delta for booking_id, delta in rows}


def to_json_list(db: Session, bookings: list[Booking]) -> list[dict]:
    deltas = score_deltas(db, [b.id for b in bookings])
    return [to_json(b, deltas.get(b.id)) for b in bookings]


def to_json_one(db: Session, b: Booking) -> dict:
    return to_json(b, score_deltas(db, [b.id]).get(b.id))


def slot_json(b: Booking, user: User | None) -> dict:
    """A taken slot as other users see it. bookingId only for the caller's own bookings."""
    mine = user is not None and b.user_id == user.id
    slot = {"start": iso(b.start), "end": iso(b.end), "mine": mine}
    if mine:
        slot["bookingId"] = b.id
    return slot


def is_running(b: Booking, t: datetime) -> bool:
    """Between start and end and not finished. Covers a booking the lifecycle loop has not activated yet."""
    return b.state in HOLDING and b.start <= t < b.end


def slot_floor(t: datetime) -> datetime:
    """Start of the slot that contains t."""
    step = get_settings().slot_minutes
    t = t.astimezone(timezone.utc).replace(second=0, microsecond=0)
    return t - timedelta(minutes=t.minute % step)


def _bad_slot(message: str) -> ApiError:
    return ApiError(400, "bad_slot", message)


def _on_grid(t: datetime) -> bool:
    return t.second == 0 and t.microsecond == 0 and t.minute % get_settings().slot_minutes == 0


def _is_overlap(e: IntegrityError) -> bool:
    orig = getattr(e, "orig", None)
    diag = getattr(orig, "diag", None)
    return getattr(orig, "sqlstate", None) == EXCLUSION_VIOLATION or getattr(diag, "constraint_name", None) == OVERLAP_CONSTRAINT


def _commit_or_slot_taken(db: Session) -> None:
    try:
        db.commit()
    except IntegrityError as e:
        db.rollback()
        if _is_overlap(e):
            raise ApiError(409, "slot_taken", "This slot overlaps another booking of the room") from None
        raise


def create(db: Session, user: User, room_id: str, start: datetime, end: datetime) -> Booking:
    s = get_settings()
    room = db.get(Room, room_id)
    if room is None:
        raise ApiError(404, "no_room", f"No room {room_id}")
    if room.type != "bookable":
        raise _bad_slot(f"{room_id} is an open room and can not be booked")
    if start.tzinfo is None or end.tzinfo is None:
        raise _bad_slot("start and end need a time zone, for example 2026-11-28T15:30:00Z")
    start, end = start.astimezone(timezone.utc), end.astimezone(timezone.utc)
    if not (_on_grid(start) and _on_grid(end)):
        raise _bad_slot(f"start and end must be on the {s.slot_minutes} min grid")
    if end <= start:
        raise _bad_slot("end must be after start")
    if end - start > timedelta(minutes=s.booking_max_minutes):
        raise _bad_slot(f"a booking can be at most {s.booking_max_minutes} min long")
    t = now()
    if start < slot_floor(t):
        raise _bad_slot("this slot is already over")
    if start > t + timedelta(days=s.booking_horizon_days):
        raise _bad_slot(f"bookings are possible at most {s.booking_horizon_days} days ahead")

    # A booking for the slot that is already running starts as active.
    b = Booking(room_id=room.id, user_id=user.id, start=start, end=end,
                state="active" if start <= t else "scheduled", created_at=t)
    db.add(b)
    _commit_or_slot_taken(db)
    return b


def _own(db: Session, user: User, booking_id: int) -> Booking:
    b = db.get(Booking, booking_id)
    if b is None:
        raise ApiError(404, "not_found", f"No booking {booking_id}")
    if b.user_id != user.id:
        raise ApiError(403, "not_yours", "This booking belongs to another user")
    return b


def mine(db: Session, user: User, past: bool = False) -> list[Booking]:
    """Current: running and upcoming bookings, plus ones whose room check is not over or that ended
    a few minutes ago, soonest first. Past: finished bookings, newest first."""
    q = select(Booking).where(Booking.user_id == user.id)
    if past:
        q = q.where(Booking.state.in_(FINISHED)).order_by(Booking.start.desc(), Booking.id.desc())
    else:
        recent = now() - timedelta(seconds=get_settings().bookings_recent_s)
        q = q.where(or_(
            Booking.state.in_(HOLDING),
            Booking.check_status.in_(["pending", "running"]),
            Booking.ended_at >= recent,
        )).order_by(Booking.start, Booking.id)
    return list(db.scalars(q))


def cancel(db: Session, user: User, booking_id: int) -> Booking:
    b = _own(db, user, booking_id)
    if b.state == "cancelled":
        return b
    if b.state != "scheduled" or b.start <= now():
        raise ApiError(409, "already_started", "A booking can only be cancelled before it starts")
    b.state = "cancelled"
    db.commit()
    return b


def end(db: Session, user: User, booking_id: int) -> Booking:
    """'I am leaving now'. The lifecycle loop starts the room check once the room has been empty long enough."""
    b = _own(db, user, booking_id)
    t = now()
    if not is_running(b, t):
        raise ApiError(409, "not_active", "Only an active booking can be ended")
    b.state, b.ended_at, b.check_status = "completed", t, "pending"
    set_outcome(db, b, "on_time")
    db.commit()
    return b


def extend(db: Session, user: User, booking_id: int) -> Booking:
    s = get_settings()
    b = _own(db, user, booking_id)
    t = now()
    if not is_running(b, t):
        raise ApiError(409, "not_active", "Only an active booking can be extended")
    new_end = b.end + timedelta(minutes=s.extend_minutes)
    if new_end - b.start > timedelta(minutes=s.booking_max_minutes):
        raise _bad_slot(f"a booking can be at most {s.booking_max_minutes} min long")
    b.state, b.end = "active", new_end
    _commit_or_slot_taken(db)
    return b


def room_slots(db: Session, room: Room, start: datetime, end: datetime) -> list[Booking]:
    """Bookings that hold a slot of the room between start and end."""
    return list(db.scalars(
        select(Booking)
        .where(Booking.room_id == room.id, Booking.state.in_(HOLDING), Booking.start < end, Booking.end > start)
        .order_by(Booking.start)
    ))
