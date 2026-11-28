"""Room check flow with a fake vision module: baseline, check, notifications."""
from datetime import timedelta

from app import vision
from app.db.models import Baseline, Booking, Notification, RoomCheck, RoomLive
from app.db.session import session_scope
from app.domain import checks
from app.domain.rooms import all_room_states
from app.domain.time import now
from app.vision.schemas import BaselineResult, CheckResult, ItemDetection, MessDetection

JPEG = b"\xff\xd8fake\xff\xd9"


def fake_vision(monkeypatch):
    monkeypatch.setattr(vision, "analyze_baseline", lambda m, j: BaselineResult(width=640, height=480))
    monkeypatch.setattr(vision, "run_check", lambda m, b, bj, aj: CheckResult(
        items=[ItemDetection(label="laptop", score=0.9, box=(1, 2, 3, 4), model="yolo26l", crop="")],
        mess=[MessDetection(label="paper cup", score=0.7, box=(5, 6, 7, 8), model="yoloe-26")],
        messScore=50, untidy=True,
    ))
    checks.publish_cmd = lambda room, payload: None


def answer(request_id: str, status: str = "ok") -> None:
    import base64
    checks.on_check_result("a-2-14", {
        "v": 1, "type": "check_result", "requestId": request_id, "status": status,
        "photo": {"format": "jpeg", "data": base64.b64encode(JPEG).decode()},
    })
    task = checks._tasks.get_nowait() if status == "ok" else None
    if task:
        checks._process(object(), task)


def test_baseline_then_check(monkeypatch):
    fake_vision(monkeypatch)
    answer(checks.start_check("a-2-14", "baseline"))
    with session_scope() as db:
        assert db.get(Baseline, "a-2-14") is not None
        t = now()
        b = Booking(room_id="a-2-14", user_id="u-anna", start=t - timedelta(hours=1), end=t, state="completed")
        db.add(b)
        db.flush()
        booking_id = b.id
    answer(checks.start_check("a-2-14", "check", booking_id))
    with session_scope() as db:
        rows = db.query(Notification).order_by(Notification.id).all()
        kinds = sorted((n.audience, n.type) for n in rows)
        assert kinds == [("staff", "mess"), ("user", "item_left"), ("user", "mess")]
        assert all(n.user_id in (None, "u-anna") for n in rows)


def test_occupied_baseline_is_not_stored(monkeypatch):
    fake_vision(monkeypatch)
    answer(checks.start_check("a-2-14", "baseline"), status="occupied")
    with session_scope() as db:
        assert db.get(Baseline, "a-2-14") is None
        assert db.query(RoomCheck).one().state == "occupied"
        assert db.query(Notification).one().type == "baseline_failed"


def test_check_without_baseline_tells_staff(monkeypatch):
    fake_vision(monkeypatch)
    answer(checks.start_check("a-2-14", "check"))
    with session_scope() as db:
        assert db.query(RoomCheck).one().state == "error"
        assert db.query(Notification).one().type == "baseline_missing"


def test_overlapping_bookings_are_refused():
    import pytest
    from sqlalchemy.exc import IntegrityError
    t = now().replace(minute=0, second=0, microsecond=0) + timedelta(hours=2)
    with session_scope() as db:
        db.add(Booking(room_id="a-2-15", user_id="u-anna", start=t, end=t + timedelta(hours=1)))
    with pytest.raises(IntegrityError):
        with session_scope() as db:
            db.add(Booking(room_id="a-2-15", user_id="u-ben", start=t + timedelta(minutes=30), end=t + timedelta(hours=2)))
    with session_scope() as db:  # touching slots are fine
        db.add(Booking(room_id="a-2-15", user_id="u-ben", start=t + timedelta(hours=1), end=t + timedelta(hours=2)))


def test_bookable_status_follows_booking_and_presence():
    t = now()
    with session_scope() as db:
        live = db.get(RoomLive, "a-1-12")
        live.last_seen_at, live.device_state, live.people = t, "online", 0
        db.add(Booking(room_id="a-1-12", user_id="u-anna", start=t - timedelta(minutes=5), end=t + timedelta(minutes=25), state="active"))
    with session_scope() as db:
        state = next(r for r in all_room_states(db) if r["id"] == "a-1-12")
        assert state["status"] == "booked" and state["occupied"] is False
        db.get(RoomLive, "a-1-12").people = 3
    with session_scope() as db:
        state = next(r for r in all_room_states(db) if r["id"] == "a-1-12")
        assert state["status"] == "in_use" and state["occupied"] is True and "people" not in state
