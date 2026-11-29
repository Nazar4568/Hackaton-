"""What the model sees: the time and every room with its state right now.

Bookable rooms never show how many people are inside, only the status.
"""
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

from sqlalchemy import select
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import Room
from app.domain.bookings import room_slots, slot_floor
from app.domain.rooms import room_state
from app.domain.time import iso, now

BUSY_WORDS = ["quiet", "quiet", "busy", "full"]  # API busy level 0-3


@dataclass
class RoomFacts:
    """Backend data for one room, used for the answer instead of what the model says."""

    room_id: str
    name: str
    status: str
    free_until: str | None


@dataclass
class AssistantContext:
    now_text: str
    rooms: list[dict]
    facts: dict[str, RoomFacts]

    def for_prompt(self) -> dict:
        return {"now": self.now_text, "rooms": self.rooms}


def _tz():
    try:
        return ZoneInfo(get_settings().display_tz)
    except ZoneInfoNotFoundError:
        return timezone.utc


def _noise_word(noise: float | None) -> str | None:
    if noise is None:
        return None
    s = get_settings()
    if noise < s.noise_quiet_below:
        return "quiet"
    return "loud" if noise >= s.noise_loud_from else "normal"


def build_context(db: Session) -> AssistantContext:
    s = get_settings()
    tz = _tz()
    t = now()
    local = t.astimezone(tz)
    day_end = datetime.combine(local.date() + timedelta(days=1), datetime.min.time(), tzinfo=tz).astimezone(timezone.utc)
    hhmm = lambda d: d.astimezone(tz).strftime("%H:%M")

    rooms: list[dict] = []
    facts: dict[str, RoomFacts] = {}
    for room in db.scalars(select(Room).order_by(Room.id)):
        state = room_state(db, room)
        entry: dict = {"roomId": room.id, "name": room.name, "type": room.type, "capacity": room.capacity}
        noise = _noise_word(state.get("noise"))
        if room.type == "bookable":
            taken = room_slots(db, room, slot_floor(t), day_end)
            free_slots, free_until = [], None
            # Free 30-minute slots, joined into ranges ("09:00-12:30") to keep the prompt short for a CPU model.
            slot, run_start = slot_floor(t), None
            while slot < day_end:
                end = slot + timedelta(minutes=s.slot_minutes)
                free = not any(b.start < end and b.end > slot for b in taken)
                if free and run_start is None:
                    run_start = slot
                if not free and run_start is not None:
                    free_slots.append(f"{hhmm(run_start)}-{hhmm(slot)}")
                    run_start = None
                slot = end
            if run_start is not None:
                free_slots.append(f"{hhmm(run_start)}-24:00")
            later = [b.start for b in taken if b.start > t]
            if state["status"] == "free" and later:
                free_until = min(later)
            entry["status"] = state["status"]
            entry["freeUntil"] = hhmm(free_until) if free_until else ("end of day" if state["status"] == "free" else None)
            entry["freeSlots"] = free_slots
            status = state["status"]
        else:
            busy = BUSY_WORDS[min(state.get("busy") or 0, 3)]
            entry["busy"] = busy
            if state.get("people") is not None:
                entry["people"] = state["people"]
            free_until = None
            status = busy if state["online"] else "offline"
        if noise:
            entry["noise"] = noise
        if not state["online"]:
            entry["offline"] = True
        rooms.append(entry)
        facts[room.id] = RoomFacts(room.id, room.name, status, iso(free_until) if free_until else None)

    now_text = f"{local.strftime('%A %d %B %Y, %H:%M')} ({getattr(tz, 'key', 'UTC')})"
    return AssistantContext(now_text=now_text, rooms=rooms, facts=facts)
