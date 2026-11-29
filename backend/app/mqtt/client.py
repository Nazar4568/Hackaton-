"""MQTT link to the room devices (docs/CONTRACT.md).

paho runs its own network thread. Handlers here only do short database writes and hand
photos to the vision queue, so incoming messages never wait for the models.
"""
import json
import logging
from datetime import timedelta

import paho.mqtt.client as mqtt
from sqlalchemy.orm import Session

from app.config import get_settings
from app.db.models import Room, RoomLive, TelemetrySample
from app.db.session import session_scope
from app.domain import checks, lifecycle
from app.domain.time import now

log = logging.getLogger(__name__)

_client: mqtt.Client | None = None
# Store one history sample per room at most this often.
SAMPLE_EVERY = timedelta(seconds=60)
_last_sample: dict[str, object] = {}


def topic(room_id: str, kind: str) -> str:
    return f"{get_settings().topic_prefix}/rooms/{room_id}/{kind}"


def start() -> None:
    global _client
    s = get_settings()
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=s.mqtt_client_id)
    client.username_pw_set(s.mqtt_username, s.mqtt_password)
    client.on_connect = _on_connect
    client.on_message = _on_message
    client.on_disconnect = lambda c, u, f, rc, p: log.warning("MQTT disconnected: %s", rc)
    client.reconnect_delay_set(min_delay=1, max_delay=30)
    client.connect_async(s.mqtt_host, s.mqtt_port, keepalive=60)
    client.loop_start()
    _client = client
    checks.publish_cmd = publish_cmd
    log.info("MQTT connecting to %s:%s", s.mqtt_host, s.mqtt_port)


def stop() -> None:
    if _client is not None:
        _client.loop_stop()
        _client.disconnect()


def publish_cmd(room_id: str, payload: dict) -> None:
    if _client is None:
        raise RuntimeError("MQTT is not started")
    _client.publish(topic(room_id, "cmd"), json.dumps(payload, separators=(",", ":")), qos=0)


def _on_connect(client, userdata, flags, reason_code, properties) -> None:
    if reason_code.is_failure:
        log.error("MQTT connect refused: %s", reason_code)
        return
    prefix = get_settings().topic_prefix
    for kind in ("telemetry", "status", "event"):
        client.subscribe(f"{prefix}/rooms/+/{kind}", qos=0)
    log.info("MQTT connected and subscribed")


def _on_message(client, userdata, msg: mqtt.MQTTMessage) -> None:
    parts = msg.topic.split("/")
    if len(parts) != 4 or parts[1] != "rooms":
        return
    room_id, kind = parts[2], parts[3]
    if not msg.payload:
        return  # cleared retained message
    try:
        data = json.loads(msg.payload)
    except ValueError:
        log.warning("bad JSON on %s", msg.topic)
        return
    if not isinstance(data, dict) or data.get("v") != 1:
        log.warning("unsupported message on %s", msg.topic)
        return
    try:
        if kind == "event":
            if data.get("type") == "check_result":
                checks.on_check_result(room_id, data)
            return
        with session_scope() as db:
            if db.get(Room, room_id) is None:
                log.info("message for unknown room %s", room_id)
                return
            if kind == "telemetry":
                _on_telemetry(db, room_id, data)
            elif kind == "status":
                _on_status(db, room_id, data)
    except Exception:
        log.exception("handling %s failed", msg.topic)


def _on_telemetry(db: Session, room_id: str, data: dict) -> None:
    people = data.get("people")
    noise = data.get("noise")
    if not isinstance(people, int) or not isinstance(noise, (int, float)):
        log.warning("bad telemetry for %s", room_id)
        return
    t = now()
    live = db.get(RoomLive, room_id) or RoomLive(room_id=room_id)
    db.add(live)
    live.device_id = data.get("deviceId")
    live.people, live.noise, live.hum = people, float(noise), data.get("hum")
    live.last_seen_at = t
    live.device_state = "online"
    if people > 0:
        live.empty_since = None
    elif live.empty_since is None:
        live.empty_since = t
    last = _last_sample.get(room_id)
    if last is None or t - last >= SAMPLE_EVERY:
        db.add(TelemetrySample(room_id=room_id, at=t, people=people, noise=float(noise)))
        _last_sample[room_id] = t


def _on_status(db: Session, room_id: str, data: dict) -> None:
    live = db.get(RoomLive, room_id) or RoomLive(room_id=room_id)
    db.add(live)
    live.device_id = data.get("deviceId")
    live.device_state = data.get("state")
    live.fw = data.get("fw", live.fw)
    if live.device_state == "online":
        live.last_seen_at = now()
        lifecycle.device_online(room_id)
