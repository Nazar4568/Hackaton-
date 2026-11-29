"""Ask the model and keep only what we can trust: known rooms, at most 3, our own facts."""
import json
import logging
import re
import time

from sqlalchemy.orm import Session

from app.assistant import client
from app.assistant.context import build_context
from app.assistant.prompt import SYSTEM_PROMPT, answer_schema, user_message
from app.config import get_settings
from app.domain.errors import ApiError

log = logging.getLogger(__name__)

MAX_ROOMS = 3
# One retry when the model does not return valid JSON.
ATTEMPTS = 2
# Small models sometimes copy the example text from the reply format instead of answering.
EXAMPLE_ANSWER = "one or two short sentences"


def _parse(text: str) -> dict | None:
    try:
        data = json.loads(text)
    except ValueError:
        return None
    if not isinstance(data, dict) or not isinstance(data.get("answer"), str) or not isinstance(data.get("rooms"), list):
        return None
    return data


def _room_keys(room_id: str, name: str) -> set[str]:
    """Ways a room can be written in text: a-2-14, A 2.14, A-2-14, 2.14."""
    short = name.split()[1] if len(name.split()) > 1 else name
    return {room_id.lower(), name.lower(), room_id.lower().replace("-", " "), short.lower(), room_id.split("-", 1)[-1].replace("-", ".")}


def _mentions_other_room(answer: str, facts: dict, kept: set[str]) -> bool:
    """True if the text names a room that is not among the checked suggestions."""
    text = answer.lower()
    for room_id, f in facts.items():
        if room_id in kept:
            continue
        if any(re.search(rf"(?<![\w.]){re.escape(k)}(?![\w])", text) for k in _room_keys(room_id, f.name)):
            return True
    return False


def ask(db: Session, query: str) -> dict:
    if not get_settings().assistant_enabled:
        raise ApiError(503, "assistant_unavailable", "The assistant is turned off")
    ctx = build_context(db)
    system, user = SYSTEM_PROMPT, user_message(ctx.for_prompt(), query)
    schema = answer_schema(list(ctx.facts))

    started = time.monotonic()
    data = None
    for attempt in range(1, ATTEMPTS + 1):
        try:
            text = client.chat(system, user, schema)
        except client.AssistantTimeout:
            raise ApiError(504, "assistant_timeout", "The assistant took too long") from None
        except client.AssistantUnavailable as e:
            log.warning("assistant unavailable: %s", e)
            raise ApiError(503, "assistant_unavailable", "The assistant is not available") from None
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
        if facts is None or room_id in seen:
            if room_id is not None and facts is None:
                log.warning("assistant suggested an unknown room %r, dropped", room_id)
            continue
        seen.add(room_id)
        reason = item.get("reason") if isinstance(item.get("reason"), str) else ""
        rooms.append({"roomId": room_id, "name": facts.name, "reason": reason.strip(),
                      "status": facts.status, "freeUntil": facts.free_until})
        if len(rooms) == MAX_ROOMS:
            break
    answer = data["answer"].strip()
    if not answer or answer.lower().rstrip(".") == EXAMPLE_ANSWER or _mentions_other_room(answer, ctx.facts, seen):
        answer = "Here are rooms that may fit." if rooms else "I could not find a room that fits. Try another time or a smaller group."
    log.info("assistant answered in %.1f s with %d rooms", time.monotonic() - started, len(rooms))
    return {"answer": answer, "rooms": rooms}


def warm_up() -> None:
    """Load the model and cache the system prompt in Ollama, so the first question is not slow."""
    if not get_settings().assistant_enabled:
        return
    started = time.monotonic()
    try:
        client.chat(SYSTEM_PROMPT, user_message({"now": "", "rooms": []}, "hello"), answer_schema([]))
        log.info("assistant model warmed up in %.1f s", time.monotonic() - started)
    except (client.AssistantUnavailable, client.AssistantTimeout) as e:
        log.warning("assistant warm-up failed: %s", type(e).__name__)
