# mock-devices

Python script that pretends to be several room devices. It follows [context/CONTRACT.md](../context/CONTRACT.md) exactly, so the backend cannot tell it from a real board.

- One process, one MQTT connection per device. Client id is the `deviceId`.
- On connect: retained `status` `online`. Last will: retained `status` `offline`. On a clean stop the script sends `offline` itself, because a clean disconnect does not fire the last will.
- `telemetry` every `MOCK_TELEMETRY_S` seconds (default 10) with `people`, `noise`, `hum`.
- `run_check`: if `people > 0` the answer is `status: "occupied"` with no photo. Otherwise a JPEG from `photos/<roomId>/` is sent in `check_result`. No photo means `status: "error"`.
- `display`: the lines are printed to the log.

## Devices

Listed in `devices.json` (room, device id, start values). `MOCK_ROOMS=a-1-01,a-2-14` in `.env` limits the script to some rooms, for example when a real board takes over a room.

## Photos

Put real 640x480 JPEG room photos into `photos/<roomId>/`. The first file by name is sent, unless a `photo` file name is set (see below). Keep each photo below about 45 KB, so the whole message stays below 64 KB.

## Change values at run time

Small HTTP endpoint on port 8090 (`MOCK_HTTP_PORT`).

```sh
curl http://localhost:8090/rooms
curl -X POST "http://localhost:8090/rooms/a-1-01?people=5"
curl -X POST "http://localhost:8090/rooms/a-2-14?people=0&hum=0.6&photo=after.jpg"
```

Fields: `people`, `noise` (base level, people add to it), `hum` (0-1), `brightness` (0-255), `photo` (file name in the room folder, empty for the first one). A change sends telemetry at once.

## Run

```sh
docker compose up mock-devices      # from the repo root, reads .env
```

Without Docker: `pip install -r requirements.txt` and `python mock.py`. The script reads the root `.env`.

Login comes from `MOCK_MQTT_USERNAME` and `MOCK_MQTT_PASSWORD` (the `mock` role). Host and port are the shared `MQTT_HOST` and `MQTT_PORT`.
