"""Database tables. Room state is computed from these, never stored as a status."""
from datetime import datetime

from sqlalchemy import (
    JSON,
    Boolean,
    DateTime,
    Float,
    ForeignKey,
    Integer,
    LargeBinary,
    String,
    Text,
)
from sqlalchemy.orm import DeclarativeBase, Mapped, mapped_column


class Base(DeclarativeBase):
    pass


class User(Base):
    __tablename__ = "users"
    id: Mapped[str] = mapped_column(String(40), primary_key=True)
    name: Mapped[str] = mapped_column(String(100))
    role: Mapped[str] = mapped_column(String(20))  # student | staff
    # Reliability score, see app/domain/reliability.py.
    score: Mapped[int] = mapped_column(Integer, default=100, server_default="100")


class Floor(Base):
    __tablename__ = "floors"
    id: Mapped[str] = mapped_column(String(40), primary_key=True)
    name: Mapped[str] = mapped_column(String(100))
    order: Mapped[int] = mapped_column(Integer)


class Room(Base):
    __tablename__ = "rooms"
    id: Mapped[str] = mapped_column(String(40), primary_key=True)
    name: Mapped[str] = mapped_column(String(100))
    floor_id: Mapped[str] = mapped_column(ForeignKey("floors.id"))
    type: Mapped[str] = mapped_column(String(20))  # open | bookable
    capacity: Mapped[int] = mapped_column(Integer)


class RoomLive(Base):
    """Latest values from the room device. One row per room, overwritten on every message."""

    __tablename__ = "room_live"
    room_id: Mapped[str] = mapped_column(ForeignKey("rooms.id"), primary_key=True)
    device_id: Mapped[str | None] = mapped_column(String(40))
    device_state: Mapped[str | None] = mapped_column(String(20))  # online | offline from `status`
    fw: Mapped[str | None] = mapped_column(String(40))
    people: Mapped[int | None] = mapped_column(Integer)
    noise: Mapped[float | None] = mapped_column(Float)
    hum: Mapped[float | None] = mapped_column(Float)
    last_seen_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True))
    # Start of the current stretch with people == 0, null while people are there.
    empty_since: Mapped[datetime | None] = mapped_column(DateTime(timezone=True))


class TelemetrySample(Base):
    """History for the forecast."""

    __tablename__ = "telemetry"
    id: Mapped[int] = mapped_column(Integer, primary_key=True, autoincrement=True)
    room_id: Mapped[str] = mapped_column(ForeignKey("rooms.id"), index=True)
    at: Mapped[datetime] = mapped_column(DateTime(timezone=True), index=True)
    people: Mapped[int] = mapped_column(Integer)
    noise: Mapped[float] = mapped_column(Float)


class Booking(Base):
    __tablename__ = "bookings"
    id: Mapped[int] = mapped_column(Integer, primary_key=True, autoincrement=True)
    room_id: Mapped[str] = mapped_column(ForeignKey("rooms.id"), index=True)
    user_id: Mapped[str] = mapped_column(ForeignKey("users.id"), index=True)
    start: Mapped[datetime] = mapped_column(DateTime(timezone=True))
    end: Mapped[datetime] = mapped_column(DateTime(timezone=True))
    # scheduled | active | completed | no_show | cancelled
    state: Mapped[str] = mapped_column(String(20), default="scheduled")
    check_in_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True))
    ended_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True))
    # on_time | left_early | overstay | no_show
    outcome: Mapped[str | None] = mapped_column(String(20))
    # Room check after the booking: null (not needed) | pending (waiting for an empty room)
    # | running (run_check sent or photo in the vision queue) | done | error | skipped
    check_status: Mapped[str | None] = mapped_column(String(20))
    created_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True))


class ReliabilityEvent(Base):
    """One score change per finished booking."""

    __tablename__ = "reliability_events"
    id: Mapped[int] = mapped_column(Integer, primary_key=True, autoincrement=True)
    user_id: Mapped[str] = mapped_column(ForeignKey("users.id"), index=True)
    booking_id: Mapped[int] = mapped_column(ForeignKey("bookings.id"), unique=True)
    outcome: Mapped[str] = mapped_column(String(20))
    # Points actually applied, after the cap.
    delta: Mapped[int] = mapped_column(Integer)
    created_at: Mapped[datetime] = mapped_column(DateTime(timezone=True))


class RoomCheck(Base):
    """One run_check sent to a device, for a booking check or for a new baseline."""

    __tablename__ = "room_checks"
    request_id: Mapped[str] = mapped_column(String(60), primary_key=True)
    room_id: Mapped[str] = mapped_column(ForeignKey("rooms.id"), index=True)
    kind: Mapped[str] = mapped_column(String(20))  # check | baseline
    booking_id: Mapped[int | None] = mapped_column(ForeignKey("bookings.id"))
    # sent | queued | done | occupied | error
    state: Mapped[str] = mapped_column(String(20), default="sent")
    attempts: Mapped[int] = mapped_column(Integer, default=1)
    sent_at: Mapped[datetime] = mapped_column(DateTime(timezone=True))
    finished_at: Mapped[datetime | None] = mapped_column(DateTime(timezone=True))
    result: Mapped[dict | None] = mapped_column(JSON)


class Baseline(Base):
    """Clean state of a room: the photo and the detections on it."""

    __tablename__ = "baselines"
    room_id: Mapped[str] = mapped_column(ForeignKey("rooms.id"), primary_key=True)
    jpeg: Mapped[bytes] = mapped_column(LargeBinary)
    result: Mapped[dict] = mapped_column(JSON)
    created_at: Mapped[datetime] = mapped_column(DateTime(timezone=True))


class Notification(Base):
    __tablename__ = "notifications"
    id: Mapped[int] = mapped_column(Integer, primary_key=True, autoincrement=True)
    audience: Mapped[str] = mapped_column(String(10))  # user | staff
    user_id: Mapped[str | None] = mapped_column(ForeignKey("users.id"), index=True)
    type: Mapped[str] = mapped_column(String(20))
    room_id: Mapped[str] = mapped_column(ForeignKey("rooms.id"))
    booking_id: Mapped[int | None] = mapped_column(ForeignKey("bookings.id"))
    text: Mapped[str] = mapped_column(Text)
    data: Mapped[dict | None] = mapped_column(JSON)
    image: Mapped[bytes | None] = mapped_column(LargeBinary)
    created_at: Mapped[datetime] = mapped_column(DateTime(timezone=True), index=True)
    read: Mapped[bool] = mapped_column(Boolean, default=False)
