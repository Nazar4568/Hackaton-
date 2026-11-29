# Device ↔ backend contract (MQTT, v1)

The exact messages between room devices (the ESP32-S3-EYE board and mock-devices) and the backend. Broker, roles, life cycle and timings are in [COMMUNICATION.md](COMMUNICATION.md). Checked against `backend/app/mqtt/client.py`, `backend/app/domain/checks.py` and `mock-devices/mock.py`.

## 1. Basics

| Item | Value |
|---|---|
| Transport | MQTT 3.1.1, plain TCP, port 1883 |
| Topic prefix | `aau-hack-ping_india/` |
| Payload | One JSON object per message, UTF-8 |
| Version | Every message has `"v": 1`. The backend and mock-devices drop anything else |
| QoS | 0 everywhere |
| Retained | Only `status` |
| Time | Devices send no timestamps. The backend uses the time a message arrived |
| Client id | Equal to `deviceId` (`eye-01`, `mock-03`), the backend uses `backend` |

## 2. Identifiers

| Name | Format | Example | Defined by |
|---|---|---|---|
| `roomId` | lowercase letters, digits, `-` | `a-2-14` | `shared/rooms.json`. The device gets it from its config |
| `deviceId` | lowercase letters, digits, `-` | `eye-01`, `mock-03` | Device config |

The device does not know the room type, bookings or users. One firmware works for every room.

## 3. Topics

| Topic | Direction |
|---|---|
| `aau-hack-ping_india/rooms/{roomId}/telemetry` | device → backend |
| `aau-hack-ping_india/rooms/{roomId}/status` | device → backend, retained, also the last will |
| `aau-hack-ping_india/rooms/{roomId}/cmd` | backend → device |
| `aau-hack-ping_india/rooms/{roomId}/event` | device → backend |

## 4. Device → backend

### 4.1 telemetry

```json
{ "v": 1, "deviceId": "eye-01", "people": 2, "noise": 48.5, "hum": 0.12 }
```

| Field | Type | Required | Meaning |
|---|---|---|---|
| `v` | int | yes | `1` |
| `deviceId` | string | yes | Sender |
| `people` | int | yes | People found by the detector in the last frame |
| `noise` | number | yes | Relative noise level in dB, not calibrated, good for comparing rooms |
| `hum` | number 0-1 | no | Share of audio energy in the projector fan band. Stored, not used yet (Planned: projector check) |

A message without an integer `people` or a numeric `noise` is dropped.

### 4.2 status

```json
{ "v": 1, "deviceId": "eye-01", "state": "online", "fw": "0.3.4" }
```

| Field | Type | Meaning |
|---|---|---|
| `state` | `"online"` or `"offline"` | Published `online` on connect. The same topic with `offline` is the MQTT last will |
| `fw` | string | Firmware version, for debugging |

Both are retained, so a backend that starts later sees the current state at once.

### 4.3 event: check_result

The answer to `run_check`.

```json
{
  "v": 1, "deviceId": "eye-01", "type": "check_result", "requestId": "che-1a2b3c4d5e",
  "status": "ok", "people": 0, "noise": 31.0,
  "photo": { "format": "jpeg", "width": 640, "height": 480, "data": "<base64>" }
}
```

| Field | Type | Required | Meaning |
|---|---|---|---|
| `type` | `"check_result"` | yes | Event type. Other types are ignored |
| `requestId` | string | yes | Copied from the command. Unknown or already answered ids are ignored |
| `status` | `"ok"`, `"occupied"`, `"error"` | yes | `ok`: photo taken. `occupied`: the device sees a person in a fresh frame, no photo. `error`: camera or other failure |
| `photo` | object | only with `ok` | JPEG 640x480, base64 in `data`. The whole message stays below 64 KB |
| `reason` | string | no | Short text for `occupied` or `error`, for logs |
| `people`, `noise`, `hum` | as in telemetry | no | Values at the moment of the check |
| `brightness` | int 0-255 | no | Mean frame brightness. Ignored for now (Planned: lights check) |

An `ok` without valid base64 in `photo.data` counts as `error`.

**Privacy rule on the device.** On `run_check` the device takes a fresh frame and runs its people detector on that same frame. If it sees anyone, it answers `occupied` and sends no photo, even if the backend asked by mistake.

## 5. Backend → device

### 5.1 cmd: run_check

```json
{ "v": 1, "cmd": "run_check", "requestId": "che-1a2b3c4d5e" }
```

Take a photo of the empty room and answer with `check_result`. `requestId` starts with `che-` for a room check after a booking and `bas-` for a clean baseline. Without an answer in 30 s the same command is sent again, 3 tries in total.

### 5.2 cmd: display

```json
{ "v": 1, "cmd": "display", "lines": ["A 2.14", "BOOKED until 10:00"] }
```

| Field | Type | Limits |
|---|---|---|
| `lines` | array of strings | At most 4 lines, at most 20 characters each |

The device does not interpret the lines. The current firmware prints them to the serial log, mock-devices log them. The backend sends:

| Room status | Lines |
|---|---|
| free | `A 2.14`, `FREE` |
| booked | `A 2.14`, `BOOKED until 10:00` |
| in use | `A 2.14`, `IN USE until 10:00` |
| extension offered | the two lines above plus `Free after you`, `Extend +30 min?` |
| checking | `A 2.14`, `CHECKING` |

Sent only to bookable rooms, only when the lines change, and again after the device comes online.

## 6. Who decides what

| Decision | Who |
|---|---|
| People count, noise | Device |
| Photo or `occupied` at the moment of a check | Device |
| Room is empty long enough (60 s) | Backend |
| Room state, busy level of open rooms | Backend |
| Check-in, no-show, left early, overstay | Backend |
| When to run a check, what the photo shows, who is notified | Backend |
| Screen text | Backend |

## 7. Example: check after a booking

1. A booking of `a-2-14` ends at 10:00.
2. The backend sees `people: 0` in telemetry for 60 s.
3. Backend → `cmd` `{"v":1,"cmd":"run_check","requestId":"che-1a2b3c4d5e"}`.
4. The device takes a fresh frame, sees nobody, sends `check_result` `ok` with the photo.
5. The backend compares the photo with the clean baseline, finds a laptop, notifies the booker with a crop.
6. Backend → `cmd` `display` `["A 2.14", "FREE"]`.

## 8. mock-devices

mock-devices follow this contract exactly, so the backend cannot tell them from the board. They answer `run_check` with a stored room photo and log `display` lines. See [mock-devices/README.md](../mock-devices/README.md).

## 9. Changing the contract

1. Adding an optional field is fine.
2. If a field changes meaning or disappears, raise `v` to 2.
3. Update this file in the same commit as the code.
