"""Booking lifecycle loop (context/CONCEPT.md, "Booking lifecycle").

One background thread wakes up every few seconds, reads bookings and the latest device values
from the database and moves bookings on: start, check-in, no-show, left early, end, overstay,
room check after an empty room, extension offer. It also keeps the device screens up to date.
All timers come from app/config.py.
"""
import logging
import threading
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

from sqlalchemy import select
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import Booking, Notification, Room, RoomCheck, RoomLive
from app.db.session import session_scope
from app.domain import checks
from app.domain.bookings import HOLDING
from app.domain.reliability import penalty_note, set_outcome
from app.domain.rooms import is_online, room_state
from app.domain.time import now

log = logging.getLogger(__name__)

_thread: threading.Thread | None = None
_stop = threading.Event()
# Last display lines sent per room. Cleared when a device comes online, so it gets them again.
_shown: dict[str, list[str]] = {}

OFFER_LINES = ["Free after you", "Extend +30 min?"]


def start() -> None:
    global _thread
    _stop.clear()
    _thread = threading.Thread(target=_run, name="lifecycle", daemon=True)
    _thread.start()


def stop() -> None:
    _stop.set()


def device_online(room_id: str) -> None:
    """Called from the MQTT thread on status online. The next tick sends the screen again."""
    _shown.pop(room_id, None)


def device_online_all() -> None:
    """Send every screen again at the next tick, for example after a demo reset."""
    _shown.clear()


def _run() -> None:
    tick_s = get_settings().lifecycle_tick_s
    log.info("lifecycle loop started, tick %.0f s", tick_s)
    while not _stop.wait(tick_s):
        try:
            tick()
        except Exception:
            log.exception("lifecycle tick failed")


def tick(t: datetime | None = None) -> None:
    t = t or now()
    to_check: list[tuple[str, int]] = []
    with session_scope() as db:
        for room in db.scalars(select(Room).where(Room.type == "bookable").order_by(Room.id)):
            _room_step(db, room, db.get(RoomLive, room.id), t, to_check)
        checks.resend_overdue(db)
    # start_check uses its own session, so it runs after the tick is committed.
    for room_id, booking_id in to_check:
        checks.start_check(room_id, "check", booking_id)
    with session_scope() as db:
        _update_displays(db)


# --- bookings ---------------------------------------------------------------


def _room_step(db: Session, room: Room, live: RoomLive | None, t: datetime, to_check: list) -> None:
    s = get_settings()
    online = is_online(live)
    people = live.people if online and live.people is not None else None
    present = people is not None and people > 0
    empty = people == 0

    holding = list(db.scalars(
        select(Booking).where(Booking.room_id == room.id, Booking.state.in_(HOLDING), Booking.start <= t)
        .order_by(Booking.start)
    ))
    for b in holding:
        if b.state == "scheduled":
            b.state = "active"
            log.info("booking %s in %s is active", b.id, room.id)
        if present and b.check_in_at is None and t < b.end:
            b.check_in_at = t
            log.info("booking %s checked in", b.id)

        if t >= b.end and b.check_in_at is None:
            # Nobody came before the end. No points are taken if the booking was shorter than the
            # no-show window (created in the middle of a slot), or if the device is offline and
            # we can not tell whether anyone came.
            window = b.end - max(b.start, b.created_at or b.start)
            if online and window >= timedelta(seconds=s.no_show_after_s):
                _no_show(db, room, b, b.end, "nobody came before it ended")
            else:
                _no_show(db, room, b, b.end, None)
        elif t >= b.end:
            _end(db, b, b.end, outcome=None if present else "on_time")
            log.info("booking %s ended at its end time, %s", b.id, "people still inside" if present else "room empty")
        elif b.check_in_at is None:
            # Nobody came yet. Without a device we can not tell, so we wait.
            since = max(b.start, b.created_at or b.start)
            if online and t - since >= timedelta(seconds=s.no_show_after_s):
                _no_show(db, room, b, t, f"nobody came within {s.no_show_after_s // 60} min")
        elif empty and live.empty_since is not None:
            away = t - max(live.empty_since, b.check_in_at)
            if away >= timedelta(seconds=s.away_after_s):
                _end(db, b, t, outcome="left_early")
                log.info("booking %s left early, room empty for %s", b.id, away)
        if b.state == "active" and present:
            _maybe_offer_extension(db, room, b, t)

    # Ended bookings with people still inside: the outcome waits until they leave.
    for b in db.scalars(select(Booking).where(
        Booking.room_id == room.id, Booking.state == "completed", Booking.outcome.is_(None), Booking.ended_at.is_not(None)
    )):
        if not online:
            continue
        grace = timedelta(seconds=s.overstay_grace_s)
        if empty:
            left_at = live.empty_since or t
            set_outcome(db, b, "overstay" if left_at - b.ended_at > grace else "on_time")
            log.info("booking %s outcome %s", b.id, b.outcome)
        elif t - b.ended_at > grace and _next_started(db, room, b, t):
            set_outcome(db, b, "overstay")
            log.info("booking %s overstay, the next booking has started", b.id)

    # Room checks waiting for an empty room. One at a time per room.
    if db.scalar(select(RoomCheck.request_id).where(
        RoomCheck.room_id == room.id, RoomCheck.state.in_(["sent", "queued"])
    )):
        return
    for b in db.scalars(select(Booking).where(Booking.room_id == room.id, Booking.check_status == "pending")
                        .order_by(Booking.ended_at)):
        if present and _next_started(db, room, b, t):
            b.check_status = "skipped"
            log.info("room check for booking %s skipped, the next booking is in the room", b.id)
            continue
        if not (online and empty and live.empty_since is not None):
            return
        last_try = db.scalar(select(RoomCheck.finished_at).where(RoomCheck.booking_id == b.id)
                             .order_by(RoomCheck.finished_at.desc().nulls_last()).limit(1))
        empty_for = t - max(live.empty_since, last_try or live.empty_since)
        if empty_for >= timedelta(seconds=s.empty_after_s):
            b.check_status = "running"
            to_check.append((room.id, b.id))
        return


def _no_show(db: Session, room: Room, b: Booking, at: datetime, reason: str | None) -> None:
    """Release the booking and tell the booker. No room check, nobody was there.
    With a reason the no-show points are taken. Without one the booking was too short to come, no points."""
    b.state, b.ended_at = "no_show", at
    if reason is None:
        set_outcome(db, b, "no_show", score=False)
        _notify(db, b, "released", "Your booking ended before you arrived.")
        log.info("booking %s ended before anyone came, too short for a no-show penalty", b.id)
        return
    delta = set_outcome(db, b, "no_show")
    _notify(db, b, "released",
            f"Your booking of {room.name} at {_hhmm(b.start)} was released, {reason}."
            + (penalty_note(delta, "no_show") if delta < 0 else ""),
            data={"delta": delta} if delta < 0 else None)
    log.info("booking %s released as no-show, %s", b.id, reason)


def _end(db: Session, b: Booking, at: datetime, outcome: str | None) -> None:
    """None as outcome means people are still inside, the loop sets it once they leave."""
    b.state, b.ended_at, b.check_status = "completed", at, "pending"
    if outcome is not None:
        set_outcome(db, b, outcome)


def _next_started(db: Session, room: Room, b: Booking, t: datetime) -> bool:
    return db.scalar(select(Booking.id).where(
        Booking.room_id == room.id, Booking.id != b.id, Booking.state.in_(HOLDING), Booking.start <= t
    )) is not None


def _maybe_offer_extension(db: Session, room: Room, b: Booking, t: datetime) -> None:
    s = get_settings()
    if not (b.end - timedelta(seconds=s.extend_offer_before_s) <= t < b.end):
        return
    if b.end - b.start + timedelta(minutes=s.extend_minutes) > timedelta(minutes=s.booking_max_minutes):
        return
    if _offer_for(db, b) is not None:
        return
    taken = db.scalar(select(Booking.id).where(
        Booking.room_id == room.id, Booking.id != b.id, Booking.state.in_(HOLDING),
        Booking.start < b.end + timedelta(minutes=s.extend_minutes), Booking.end > b.end,
    ))
    if taken is not None:
        return
    _notify(db, b, "extend_offer",
            f"Your booking of {room.name} ends at {_hhmm(b.end)}. The next {s.extend_minutes} min are free, extend?",
            data={"end": b.end.astimezone(timezone.utc).isoformat()})
    log.info("extension offered for booking %s", b.id)


def _offer_for(db: Session, b: Booking) -> Notification | None:
    return db.scalar(select(Notification).where(Notification.booking_id == b.id, Notification.type == "extend_offer"))


def _notify(db: Session, b: Booking, type_: str, text: str, data: dict | None = None) -> None:
    db.add(Notification(audience="user", user_id=b.user_id, type=type_, room_id=b.room_id, booking_id=b.id,
                        text=text, data=data, created_at=now()))


# --- device screen ----------------------------------------------------------


def _update_displays(db: Session) -> None:
    for room in db.scalars(select(Room).where(Room.type == "bookable")):
        state = room_state(db, room)
        if not state["online"]:
            _shown.pop(room.id, None)
            continue
        lines = _lines(db, room, state["status"])
        if _shown.get(room.id) != lines and checks.send_cmd(room.id, {"v": 1, "cmd": "display", "lines": lines}):
            _shown[room.id] = lines
            log.info("display %s: %s", room.id, " | ".join(lines))


def _lines(db: Session, room: Room, status: str) -> list[str]:
    t = now()
    if status in ("booked", "in_use"):
        b = db.scalar(select(Booking).where(
            Booking.room_id == room.id, Booking.state == "active", Booking.start <= t, Booking.end > t
        ))
        until = _hhmm(b.end) if b else ""
        lines = [room.name, f"{'BOOKED' if status == 'booked' else 'IN USE'} until {until}"]
        offer = _offer_for(db, b) if b else None
        if offer is not None and (offer.data or {}).get("end") == b.end.astimezone(timezone.utc).isoformat():
            lines += OFFER_LINES
    elif status == "checking":
        lines = [room.name, "CHECKING"]
    else:
        lines = [room.name, "FREE"]
    return [line[:20] for line in lines[:4]]


def _hhmm(t: datetime) -> str:
    try:
        tz = ZoneInfo(get_settings().display_tz)
    except ZoneInfoNotFoundError:
        tz = timezone.utc
    return t.astimezone(tz).strftime("%H:%M")
