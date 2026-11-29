"""Room checks and baselines (context/MESS_CHECK.md).

One background thread owns the vision models and works through a queue, so the models are
never touched by two threads. MQTT handlers and endpoints only put tasks into the queue.
The lifecycle loop decides when a check starts and calls resend_overdue on every tick.
"""
import base64
import binascii
import logging
import queue
import threading
import uuid
from dataclasses import dataclass
from datetime import timedelta

from sqlalchemy import select
from sqlalchemy.orm import Session

from app import vision
from app.config import get_settings
from app.db.models import Baseline, Booking, Notification, Room, RoomCheck
from app.db.session import session_scope
from app.domain.reliability import lost_points, penalty_note
from app.domain.time import now

log = logging.getLogger(__name__)


@dataclass
class VisionTask:
    request_id: str
    jpeg: bytes


_tasks: "queue.Queue[VisionTask | None]" = queue.Queue()
_worker: threading.Thread | None = None
# Set by the MQTT module at startup, kept as a callable so this module does not import it.
publish_cmd = None

# What a finished check means for the booking it belongs to. An occupied room is tried again later.
BOOKING_STATUS = {"done": "done", "error": "error", "occupied": "pending"}


def send_cmd(room_id: str, payload: dict) -> bool:
    if publish_cmd is None:
        log.warning("MQTT is off, %s for %s not sent", payload.get("cmd"), room_id)
        return False
    try:
        publish_cmd(room_id, payload)
        return True
    except Exception:
        log.exception("sending %s to %s failed", payload.get("cmd"), room_id)
        return False


def start_check(room_id: str, kind: str, booking_id: int | None = None) -> str:
    """Create a check record and send run_check to the room device. Returns requestId."""
    request_id = f"{kind[:3]}-{uuid.uuid4().hex[:10]}"
    with session_scope() as db:
        db.add(RoomCheck(request_id=request_id, room_id=room_id, kind=kind, booking_id=booking_id, sent_at=now()))
        if booking_id is not None:
            booking = db.get(Booking, booking_id)
            if booking is not None:
                booking.check_status = "running"
    send_cmd(room_id, {"v": 1, "cmd": "run_check", "requestId": request_id})
    log.info("run_check %s sent to %s (%s)", request_id, room_id, kind)
    return request_id


def resend_overdue(db: Session) -> None:
    """Send run_check again if the device did not answer in time. After the last try the check is an error."""
    s = get_settings()
    t = now()
    overdue = db.scalars(select(RoomCheck).where(
        RoomCheck.state == "sent", RoomCheck.sent_at < t - timedelta(seconds=s.check_timeout_s)
    )).all()
    for check in overdue:
        if check.attempts >= s.check_max_attempts:
            log.warning("run_check %s for %s got no answer after %d tries", check.request_id, check.room_id, check.attempts)
            _finish(db, check, "error")
            continue
        check.attempts += 1
        check.sent_at = t
        send_cmd(check.room_id, {"v": 1, "cmd": "run_check", "requestId": check.request_id})
        log.info("run_check %s resent to %s, try %d", check.request_id, check.room_id, check.attempts)


def _finish(db: Session, check: RoomCheck, state: str) -> None:
    check.state, check.finished_at = state, now()
    if check.booking_id is not None:
        booking = db.get(Booking, check.booking_id)
        if booking is not None and booking.check_status == "running":
            booking.check_status = BOOKING_STATUS.get(state, "error")


def on_check_result(room_id: str, msg: dict) -> None:
    """Called from the MQTT thread for every check_result event."""
    request_id = msg.get("requestId")
    status = msg.get("status")
    with session_scope() as db:
        check = db.get(RoomCheck, request_id)
        if check is None or check.room_id != room_id or check.state not in ("sent",):
            log.info("ignoring check_result %s for %s", request_id, room_id)
            return
        log.info("check_result %s from %s: %s", request_id, room_id, status)
        if status == "occupied":
            _finish(db, check, "occupied")
            if check.kind == "baseline":
                _notify_staff(db, room_id, "baseline_failed",
                              f"People in {_room_name(db, room_id)}, the baseline was not changed. Try later.")
            return
        if status != "ok":
            _finish(db, check, "error")
            return
        try:
            jpeg = base64.b64decode(msg["photo"]["data"], validate=True)
        except (KeyError, TypeError, binascii.Error):
            _finish(db, check, "error")
            log.warning("check_result %s has no valid photo", request_id)
            return
        check.state = "queued"
    _tasks.put(VisionTask(request_id=request_id, jpeg=jpeg))


def start_worker() -> None:
    global _worker
    _worker = threading.Thread(target=_run_worker, name="vision-worker", daemon=True)
    _worker.start()


def stop_worker() -> None:
    _tasks.put(None)


def _run_worker() -> None:
    models = None
    if get_settings().vision_enabled:
        try:
            models = vision.load_models()
            log.info("vision models loaded")
        except NotImplementedError:
            log.warning("vision module not implemented yet, checks will fail")
        except Exception:
            log.exception("loading vision models failed")
    while True:
        task = _tasks.get()
        if task is None:
            return
        try:
            _process(models, task)
        except Exception:
            log.exception("vision task %s failed", task.request_id)
            with session_scope() as db:
                check = db.get(RoomCheck, task.request_id)
                if check:
                    _finish(db, check, "error")


def _process(models, task: VisionTask) -> None:
    with session_scope() as db:
        check = db.get(RoomCheck, task.request_id)
        if check is None:
            return
        if models is None:
            raise RuntimeError("vision models are not loaded")

        if check.kind == "baseline":
            result = vision.analyze_baseline(models, task.jpeg)
            row = db.get(Baseline, check.room_id)
            if row is None:
                row = Baseline(room_id=check.room_id, jpeg=task.jpeg, result={}, created_at=now())
                db.add(row)
            row.jpeg, row.result, row.created_at = task.jpeg, result.model_dump(mode="json"), now()
            _finish(db, check, "done")
            log.info("baseline for %s stored, %d objects", check.room_id, len(result.detections))
            return

        baseline = db.get(Baseline, check.room_id)
        if baseline is None:
            _finish(db, check, "error")
            _notify_staff(db, check.room_id, "baseline_missing",
                          f"{_room_name(db, check.room_id)} has no clean baseline yet, the room check was skipped.")
            return
        result = vision.run_check(
            models, vision.BaselineResult.model_validate(baseline.result), baseline.jpeg, task.jpeg
        )
        check.result = result.model_dump(mode="json", by_alias=True, exclude={"annotated"})
        _finish(db, check, "done")
        log.info("check %s for %s: %d items, %d mess, %d unexplained, messScore %s",
                 check.request_id, check.room_id, len(result.items), len(result.mess),
                 len(result.unexplained), result.messScore)
        _notify_after_check(db, check, result)
        # The after photo is not stored. Only the staff notification keeps the annotated copy.


def _room_name(db: Session, room_id: str) -> str:
    room = db.get(Room, room_id)
    return room.name if room else room_id


def _notify_after_check(db, check: RoomCheck, result: "vision.CheckResult") -> None:
    booking = db.get(Booking, check.booking_id) if check.booking_id else None
    room = check.room_id
    name = _room_name(db, room)
    if booking is not None:
        # The booking outcome is set before the check starts, so its score change is known here.
        lost = lost_points(db, booking.id)
        for item in result.items:
            data = {"label": item.label}
            text = f"Looks like a {item.label} was left in {name}."
            if lost:
                data["delta"] = lost[0]
                text += penalty_note(*lost)
            db.add(Notification(
                audience="user", user_id=booking.user_id, type="item_left", room_id=room, booking_id=booking.id,
                text=text, data=data, image=base64.b64decode(item.crop) if item.crop else None, created_at=now(),
            ))
        if result.untidy and result.mess:
            db.add(Notification(
                audience="user", user_id=booking.user_id, type="mess", room_id=room, booking_id=booking.id,
                text=f"Looks like {name} may not have been tidied after your booking", created_at=now(),
            ))
    if result.untidy or result.unexplained:
        db.add(Notification(
            audience="staff", type="mess", room_id=room, booking_id=booking.id if booking else None,
            text=f"{name} may need cleaning",
            data={"messScore": result.messScore, "mess": [m.label for m in result.mess], "unexplained": len(result.unexplained)},
            image=base64.b64decode(result.annotated) if result.annotated else None, created_at=now(),
        ))


def _notify_staff(db, room_id: str, type_: str, text: str) -> None:
    db.add(Notification(audience="staff", type=type_, room_id=room_id, text=text, created_at=now()))


def pending_checks(db) -> list[RoomCheck]:
    return list(db.scalars(select(RoomCheck).where(RoomCheck.state.in_(["sent", "queued"]))))
