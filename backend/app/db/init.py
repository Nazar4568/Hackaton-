"""Create tables, the no-overlap rule for bookings, and seed rooms from shared/rooms.json."""
import json
import logging

from sqlalchemy import text

from app.config import get_settings
from app.db.models import Base, Floor, Room, RoomLive, User
from app.db.session import engine, session_scope

log = logging.getLogger(__name__)

# Two active or scheduled bookings of the same room may not overlap in time.
NO_OVERLAP_SQL = """
DO $$
BEGIN
  IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = 'bookings_no_overlap') THEN
    ALTER TABLE bookings ADD CONSTRAINT bookings_no_overlap
      EXCLUDE USING gist (room_id WITH =, tstzrange(start, "end") WITH &&)
      WHERE (state IN ('scheduled', 'active'));
  END IF;
END $$;
"""


# Columns added after the first release. create_all does not add columns to existing tables.
ADD_COLUMNS_SQL = [
    "ALTER TABLE bookings ADD COLUMN IF NOT EXISTS check_status VARCHAR(20)",
    "ALTER TABLE bookings ADD COLUMN IF NOT EXISTS created_at TIMESTAMPTZ",
    "ALTER TABLE users ADD COLUMN IF NOT EXISTS score INTEGER NOT NULL DEFAULT 100",
]


def init_db() -> None:
    with engine.begin() as conn:
        conn.execute(text("CREATE EXTENSION IF NOT EXISTS btree_gist"))
    Base.metadata.create_all(engine)
    with engine.begin() as conn:
        for sql in ADD_COLUMNS_SQL:
            conn.execute(text(sql))
        conn.execute(text(NO_OVERLAP_SQL))
    seed()


def seed() -> None:
    """Insert or update floors, rooms and demo users. Never deletes anything."""
    data = json.loads(get_settings().rooms_file.read_text(encoding="utf-8"))
    with session_scope() as db:
        for f in data["floors"]:
            db.merge(Floor(id=f["id"], name=f["name"], order=f["order"]))
        db.flush()
        for r in data["rooms"]:
            db.merge(Room(id=r["id"], name=r["name"], floor_id=r["floorId"], type=r["type"], capacity=r["capacity"]))
            if db.get(RoomLive, r["id"]) is None:
                db.add(RoomLive(room_id=r["id"]))
        for u in data.get("users", []):
            user = db.get(User, u["id"])
            if user is None:
                db.add(User(id=u["id"], name=u["name"], role=u["role"], score=get_settings().score_start))
            else:
                user.name, user.role = u["name"], u["role"]
    log.info("seeded %d rooms", len(data["rooms"]))
