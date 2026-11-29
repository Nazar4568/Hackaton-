# mock-devices

Python script that pretends to be several room devices. It follows [context/CONTRACT.md](../context/CONTRACT.md) exactly, so the backend cannot tell it from a real board.

- One process, one MQTT connection per device. Client id is the `deviceId`.
- On connect: retained `status` `online`. Last will: retained `status` `offline`. On a clean stop the script sends `offline` itself, because a clean disconnect does not fire the last will.
- `telemetry` every `MOCK_TELEMETRY_S` seconds (default 10) with `people`, `noise`, `hum`.
- `run_check`: if `people > 0` the answer is `status: "occupied"` with no photo. Otherwise a JPEG from `photos/<roomId>/` is sent in `check_result`. No photo means `status: "error"`.
- `display`: the lines are printed to the log.

## Devices

Listed in `devices.json` (room, device id, start values). `MOCK_ROOMS` in `.env` limits the script to some rooms. The real board takes room `a-2-14`, so `.env.example` lists every room except `a-2-14`. Two devices must never publish for the same room. Leave `MOCK_ROOMS` empty to simulate all rooms when the board is not running.

## Photos

Put real 640x480 JPEG room photos into `photos/<roomId>/`. A room can have several, for example:

```
photos/a-2-14/clean.jpg     empty, tidy room, for the baseline
photos/a-2-14/after.jpg     the same view with a forgotten laptop and cups
```

`run_check` sends the selected photo. With nothing selected it sends the first file by name. Select a photo over HTTP (see below), the choice stays until it is changed. `GET /rooms` lists the photos of every room. Keep each photo below about 45 KB, so the whole message stays below 64 KB. The folder is mounted into the container, new photos need no rebuild.

Demo: select `clean.jpg`, press "set baseline" as staff, then select `after.jpg` before the booking ends.

## Change values at run time

Small HTTP endpoint on port 8090 (`MOCK_HTTP_PORT`).

```sh
curl http://localhost:8090/rooms
curl -X POST "http://localhost:8090/rooms/a-1-01?people=5"
curl -X POST "http://localhost:8090/rooms/a-2-15?photo=clean.jpg"
curl -X POST "http://localhost:8090/rooms/a-2-15?people=0&hum=0.6&photo=after.jpg"
```

Fields: `people`, `noise` (base level, people add to it), `hum` (0-1), `brightness` (0-255), `photo` (file name in the room folder, empty for the first one, an unknown name gives 400). A change sends telemetry at once.

`answer` is a test hook for `run_check`: `auto` (default, follows the contract), `occupied` (says people are inside even if `people` is 0, like a detector that disagrees with telemetry), `error`, `none` (no answer, to test the resend). It stays until it is changed.

## Run

```sh
docker compose up mock-devices      # from the repo root, reads .env
```

Without Docker: `pip install -r requirements.txt` and `python mock.py`. The script reads the root `.env`.

Login comes from `MOCK_MQTT_USERNAME` and `MOCK_MQTT_PASSWORD` (the `mock` role). Host and port are the shared `MQTT_HOST` and `MQTT_PORT`.
