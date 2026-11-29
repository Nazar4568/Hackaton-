"""Ask the model and keep only what we can trust: known rooms, at most 3, our own facts."""
import json
import logging
import re
import time

from sqlalchemy.orm import Session

from app.assistant import client
from app.assistant.context import build_context
from app.assistant.prompt import EXAMPLE_ANSWER, SYSTEM_PROMPT, user_message
from app.config import get_settings
from app.domain.errors import ApiError

log = logging.getLogger(__name__)

MAX_ROOMS = 3
# One retry when the model does not return valid JSON.
ATTEMPTS = 2


def _parse(text: str) -> dict | None:
    """The reply as a dict. Tolerates text around the JSON object for providers without a JSON mode."""
    match = re.search(r"\{.*\}", text, re.DOTALL)
    try:
        data = json.loads(match.group(0) if match else text)
    except ValueError:
        return None
    if not isinstance(data, dict) or not isinstance(data.get("answer"), str) or not isinstance(data.get("rooms"), list):
        return None
    return data


def ask(db: Session, query: str) -> dict:
    if not get_settings().assistant_enabled:
        raise ApiError(503, "assistant_unavailable", "The assistant is turned off")
    ctx = build_context(db)
    user = user_message(ctx.for_prompt(), query)

    started = time.monotonic()
    data = None
    for attempt in range(1, ATTEMPTS + 1):
        try:
            text = client.chat(SYSTEM_PROMPT, user)
        except client.AssistantUnavailable:
            raise ApiError(503, "assistant_unavailable", "The assistant is busy or not available") from None
        data = _parse(text)
        if data is not None:
            break
        log.warning("assistant answer is not valid JSON (try %d)", attempt)
    if data is None:
        raise ApiError(502, "assistant_bad_answer", "The assistant gave an answer we could not read")

    rooms, seen = [], set()
    for item in data["rooms"]:
        room_id = item.get("roomId") if isinstance(item, dict) else None
        facts = ctx.facts.get(room_id) if isinstance(room_id, str) else None
        if facts is None:
            if room_id is not None:
                log.warning("assistant suggested an unknown room %r, dropped", room_id)
            continue
        if room_id in seen:
            continue
        seen.add(room_id)
        reason = item.get("reason") if isinstance(item.get("reason"), str) else ""
        rooms.append({"roomId": room_id, "name": facts.name, "reason": reason.strip(),
                      "status": facts.status, "freeUntil": facts.free_until})
        if len(rooms) == MAX_ROOMS:
            break

    answer = data["answer"].strip()
    if not answer or answer == EXAMPLE_ANSWER:
        answer = "Here are rooms that may fit." if rooms else "I could not find a room that fits."
    log.info("assistant answered in %.1f s with %d rooms", time.monotonic() - started, len(rooms))
    return {"answer": answer, "rooms": rooms}
