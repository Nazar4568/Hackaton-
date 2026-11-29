"""Fake room devices. Follows context/CONTRACT.md exactly.

One process runs several devices. Each device has its own MQTT connection, because the
client id and the last will are per connection. People, noise, hum and the check photo
can be changed at run time over a small HTTP endpoint (see README.md).
"""
import base64
import json
import logging
import os
import random
import signal
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

import paho.mqtt.client as mqtt

HERE = Path(__file__).resolve().parent
FW_VERSION = "mock-0.1.0"
# CONTRACT.md 4.3: one check_result message should stay below about 64 KB.
MAX_MESSAGE_BYTES = 64 * 1024
ANSWERS = ("auto", "occupied", "error", "none")

log = logging.getLogger("mock")


def env(name: str, default: str = "") -> str:
    return os.environ.get(name, default)


def load_dotenv(path: Path) -> None:
    """Read KEY=VALUE lines from the root .env when running outside Docker. Never logs values."""
    if not path.is_file():
        return
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        os.environ.setdefault(key.strip(), value.strip())


def jpeg_size(data: bytes) -> tuple[int, int] | None:
    """Width and height from the JPEG SOF marker, without an image library."""
    i = 2
    while i + 9 < len(data):
        if data[i] != 0xFF:
            return None
        marker = data[i + 1]
        length = int.from_bytes(data[i + 2:i + 4], "big")
        if marker in (0xC0, 0xC1, 0xC2):
            height = int.from_bytes(data[i + 5:i + 7], "big")
            width = int.from_bytes(data[i + 7:i + 9], "big")
            return width, height
        i += 2 + length
    return None


class Device:
    def __init__(self, cfg: dict, settings: dict) -> None:
        self.device_id: str = cfg["deviceId"]
        self.room_id: str = cfg["roomId"]
        self.people: int = int(cfg.get("people", 0))
        self.noise_base: float = float(cfg.get("noise", 35.0))
        self.hum: float = float(cfg.get("hum", 0.02))
        self.brightness: int = int(cfg.get("brightness", 180))
        self.photo: str | None = cfg.get("photo")  # file name in photos/<roomId>/, None = first file
        # Test hook for run_check: auto (follow the contract), occupied, error, none (no answer).
        self.answer: str = "auto"
        self.settings = settings
        self.lock = threading.Lock()
        prefix = settings["prefix"]
        self.t_telemetry = f"{prefix}/rooms/{self.room_id}/telemetry"
        self.t_status = f"{prefix}/rooms/{self.room_id}/status"
        self.t_cmd = f"{prefix}/rooms/{self.room_id}/cmd"
        self.t_event = f"{prefix}/rooms/{self.room_id}/event"

        c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=self.device_id, protocol=mqtt.MQTTv311)
        c.username_pw_set(settings["username"], settings["password"])
        c.will_set(self.t_status, self._status("offline"), qos=0, retain=True)
        c.on_connect = self._on_connect
        c.on_disconnect = lambda cl, u, f, rc, p: log.warning("%s disconnected: %s", self.device_id, rc)
        c.on_message = self._on_message
        c.reconnect_delay_set(min_delay=1, max_delay=30)
        self.client = c

    # --- messages -------------------------------------------------------

    def _status(self, state: str) -> str:
        return json.dumps({"v": 1, "deviceId": self.device_id, "state": state, "fw": FW_VERSION})

    def _noise(self) -> float:
        # Louder with more people, with a little jitter.
        value = self.noise_base + 1.5 * self.people + random.uniform(-1.5, 1.5)
        return round(value, 1)

    def telemetry(self) -> dict:
        with self.lock:
            return {"v": 1, "deviceId": self.device_id, "people": self.people,
                    "noise": self._noise(), "hum": round(self.hum, 3)}

    def publish_telemetry(self) -> None:
        if self.client.is_connected():
            self.client.publish(self.t_telemetry, json.dumps(self.telemetry()), qos=0)

    # --- MQTT callbacks -------------------------------------------------

    def _on_connect(self, client, userdata, flags, reason_code, properties) -> None:
        if reason_code.is_failure:
            log.error("%s connect refused: %s", self.device_id, reason_code)
            return
        client.subscribe(self.t_cmd, qos=0)
        client.publish(self.t_status, self._status("online"), qos=0, retain=True)
        log.info("%s online as room %s", self.device_id, self.room_id)
        self.publish_telemetry()

    def _on_message(self, client, userdata, msg) -> None:
        try:
            cmd = json.loads(msg.payload)
        except ValueError:
            log.warning("%s bad cmd JSON", self.device_id)
            return
        if not isinstance(cmd, dict) or cmd.get("v") != 1:
            return
        if cmd.get("cmd") == "display":
            lines = [str(x)[:20] for x in (cmd.get("lines") or [])][:4]
            log.info("%s DISPLAY %s", self.device_id, " | ".join(lines))
        elif cmd.get("cmd") == "run_check":
            # Answer from another thread so the network loop is not blocked by file reads.
            threading.Thread(target=self._run_check, args=(cmd.get("requestId"),), daemon=True).start()

    def _run_check(self, request_id: str | None) -> None:
        with self.lock:
            people, hum, brightness, photo_name = self.people, self.hum, self.brightness, self.photo
            noise, answer = self._noise(), self.answer
        if answer == "none":
            log.info("%s run_check %s: no answer (test hook)", self.device_id, request_id)
            return
        msg = {"v": 1, "deviceId": self.device_id, "type": "check_result", "requestId": request_id,
               "people": people, "noise": noise, "hum": round(hum, 3), "brightness": brightness}
        if answer in ("occupied", "error"):
            msg["status"] = answer
        elif people > 0:
            # Privacy rule from the contract: never take a photo while people are in the room.
            msg["status"] = "occupied"
        else:
            jpeg = self._load_photo(photo_name)
            if jpeg is None:
                msg["status"] = "error"
            else:
                width, height = jpeg_size(jpeg) or (640, 480)
                msg["status"] = "ok"
                msg["photo"] = {"format": "jpeg", "width": width, "height": height,
                                "data": base64.b64encode(jpeg).decode()}
        payload = json.dumps(msg, separators=(",", ":"))
        if len(payload) > MAX_MESSAGE_BYTES:
            log.warning("%s check_result is %d bytes, above the 64 KB limit", self.device_id, len(payload))
        self.client.publish(self.t_event, payload, qos=0)
        log.info("%s run_check %s -> %s (%d bytes)", self.device_id, request_id, msg["status"], len(payload))

    def photos(self) -> list[Path]:
        """JPEG files in photos/<roomId>/, sorted by name (for example after.jpg, clean.jpg)."""
        folder = self.settings["photos"] / self.room_id
        if not folder.is_dir():
            return []
        return sorted(p for p in folder.iterdir() if p.suffix.lower() in (".jpg", ".jpeg"))

    def _load_photo(self, name: str | None) -> bytes | None:
        files = self.photos()
        if name:
            files = [p for p in files if p.name == name]
        if not files:
            log.warning("%s no photo %s for room %s", self.device_id, name or "", self.room_id)
            return None
        return files[0].read_bytes()

    # --- control --------------------------------------------------------

    def update(self, values: dict) -> None:
        # Check first, so a bad request changes nothing.
        if values.get("photo") and values["photo"] not in {p.name for p in self.photos()}:
            raise ValueError(f"no photo {values['photo']} in photos/{self.room_id}/")
        if "answer" in values and values["answer"] not in ANSWERS:
            raise ValueError(f"answer must be one of {', '.join(ANSWERS)}")
        with self.lock:
            if "people" in values:
                self.people = max(0, int(values["people"]))
            if "noise" in values:
                self.noise_base = float(values["noise"])
            if "hum" in values:
                self.hum = min(1.0, max(0.0, float(values["hum"])))
            if "brightness" in values:
                self.brightness = min(255, max(0, int(values["brightness"])))
            if "photo" in values:
                self.photo = values["photo"] or None
            if "answer" in values:
                self.answer = values["answer"]
        log.info("%s set %s", self.device_id, values)
        self.publish_telemetry()

    def view(self) -> dict:
        with self.lock:
            return {"deviceId": self.device_id, "roomId": self.room_id, "people": self.people,
                    "noise": self.noise_base, "hum": self.hum, "brightness": self.brightness,
                    "photo": self.photo, "photos": [p.name for p in self.photos()], "answer": self.answer,
                    "connected": self.client.is_connected()}

    def start(self) -> None:
        self.client.connect_async(self.settings["host"], self.settings["port"], keepalive=30)
        self.client.loop_start()

    def stop(self) -> None:
        # A clean disconnect does not fire the last will, so say offline ourselves.
        if self.client.is_connected():
            self.client.publish(self.t_status, self._status("offline"), qos=0, retain=True).wait_for_publish(2)
        self.client.disconnect()
        self.client.loop_stop()


def make_handler(devices: dict[str, Device]):
    """GET /rooms lists the devices. POST /rooms/<roomId>?people=3&noise=40&hum=0.6&photo=after.jpg changes one."""

    class Handler(BaseHTTPRequestHandler):
        def _send(self, code: int, body: object) -> None:
            data = json.dumps(body, indent=2).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self) -> None:
            url = urlparse(self.path)
            if url.path in ("/", "/rooms"):
                self._send(200, [d.view() for d in devices.values()])
            else:
                self._send(404, {"error": "not found"})

        def do_POST(self) -> None:
            url = urlparse(self.path)
            parts = url.path.strip("/").split("/")
            if len(parts) != 2 or parts[0] != "rooms" or parts[1] not in devices:
                self._send(404, {"error": "unknown room"})
                return
            values = {k: v[-1] for k, v in parse_qs(url.query, keep_blank_values=True).items()}
            length = int(self.headers.get("Content-Length") or 0)
            if length:
                try:
                    values |= json.loads(self.rfile.read(length))
                except ValueError:
                    self._send(400, {"error": "body must be JSON"})
                    return
            try:
                devices[parts[1]].update(values)
            except (TypeError, ValueError) as e:
                self._send(400, {"error": str(e)})
                return
            self._send(200, devices[parts[1]].view())

        def log_message(self, fmt, *args) -> None:
            pass

    return Handler


def main() -> None:
    load_dotenv(HERE.parent / ".env")
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    settings = {
        "host": env("MQTT_HOST", "mqtt.flespi.io"),
        "port": int(env("MQTT_PORT", "1883")),
        "username": env("MOCK_MQTT_USERNAME"),
        "password": env("MOCK_MQTT_PASSWORD"),
        "prefix": env("TOPIC_PREFIX", "aau-hack-ping_india"),
        "photos": Path(env("MOCK_PHOTOS_DIR", str(HERE / "photos"))),
    }
    if not settings["username"]:
        log.warning("MOCK_MQTT_USERNAME is empty, the broker will most likely refuse the login")
    interval = float(env("MOCK_TELEMETRY_S", "10"))
    config = json.loads(Path(env("MOCK_DEVICES_FILE", str(HERE / "devices.json"))).read_text(encoding="utf-8"))
    only = {r.strip() for r in env("MOCK_ROOMS").split(",") if r.strip()}
    devices = {c["roomId"]: Device(c, settings) for c in config["devices"] if not only or c["roomId"] in only}

    log.info("starting %d devices against %s:%s", len(devices), settings["host"], settings["port"])
    for d in devices.values():
        d.start()

    port = int(env("MOCK_HTTP_PORT", "8090"))
    server = ThreadingHTTPServer(("0.0.0.0", port), make_handler(devices))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    log.info("control endpoint on http://localhost:%d/rooms", port)

    stop = threading.Event()
    signal.signal(signal.SIGTERM, lambda *_: stop.set())
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    while not stop.wait(interval):
        for d in devices.values():
            d.publish_telemetry()

    log.info("stopping, sending offline")
    server.shutdown()
    for d in devices.values():
        d.stop()


if __name__ == "__main__":
    main()
