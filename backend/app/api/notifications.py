"""Notifications (context/API.md, section 6). Endpoints are plain def, FastAPI runs them in its thread pool."""
from fastapi import APIRouter, Depends, Response
from sqlalchemy import or_, select
from sqlalchemy.orm import Session

from app.api.deps import require_user
from app.db.models import Notification, User
from app.db.session import get_db
from app.domain.errors import ApiError
from app.domain.time import iso

router = APIRouter(prefix="/api/notifications", tags=["notifications"])

# The web app shows the newest ones, older ones stay in the database.
LIST_LIMIT = 50


def _visible(user: User):
    """A user sees their own notifications. Staff also sees the staff ones."""
    own = (Notification.audience == "user") & (Notification.user_id == user.id)
    return or_(own, Notification.audience == "staff") if user.role == "staff" else own


def _to_json(n: Notification) -> dict:
    return {
        "id": n.id, "audience": n.audience, "type": n.type, "roomId": n.room_id, "bookingId": n.booking_id,
        "text": n.text, "imageUrl": f"/api/notifications/{n.id}/image" if n.image else None,
        "data": n.data or {}, "createdAt": iso(n.created_at), "read": n.read,
    }


def _get(db: Session, user: User, notification_id: int) -> Notification:
    n = db.scalar(select(Notification).where(Notification.id == notification_id, _visible(user)))
    if n is None:
        raise ApiError(404, "not_found", f"No notification {notification_id}")
    return n


@router.get("")
def list_notifications(db: Session = Depends(get_db), user: User = Depends(require_user)) -> dict:
    rows = db.scalars(select(Notification).where(_visible(user))
                      .order_by(Notification.created_at.desc(), Notification.id.desc()).limit(LIST_LIMIT))
    return {"notifications": [_to_json(n) for n in rows]}


@router.post("/{notification_id}/read")
def mark_read(notification_id: int, db: Session = Depends(get_db), user: User = Depends(require_user)) -> dict:
    n = _get(db, user, notification_id)
    n.read = True
    db.commit()
    return _to_json(n)


@router.get("/{notification_id}/image")
def notification_image(notification_id: int, db: Session = Depends(get_db), user: User = Depends(require_user)) -> Response:
    n = _get(db, user, notification_id)
    if not n.image:
        raise ApiError(404, "no_image", "This notification has no image")
    return Response(content=n.image, media_type="image/jpeg", headers={"Cache-Control": "private, max-age=3600"})
