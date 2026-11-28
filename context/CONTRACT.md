# Device ↔ Backend Contract (v1)

How room devices (ESP32-S3-EYE in Velxio, mock-devices script) and the backend talk to each other.
Every device and the mock-devices script must follow this exactly. Do not change it without telling the team in the chat.

## 1. Basics

| Item | Value |
|---|---|
| Transport | MQTT 3.1.1 over plain TCP, port 1883. TLS does not work on the ESP32-S3-EYE in Velxio (tested: every TLS handshake fails with mbedTLS error -30592, also plain HTTPS) |
| Broker | **Final:** our own Mosquitto in Docker on a cloud VM with port 1883 open, so the Velxio boards can reach it (Velxio sees only the internet, not a laptop). **Until it is up and as fallback:** flespi, `mqtt.flespi.io`, port 1883. Every flespi account has its own isolated namespace. Backend, mock-devices and firmware switch between the two only through `.env` and `secrets.h`. A local Mosquitto in `docker-compose` serves offline runs with mock-devices only |
| Login | Same three roles on both brokers: `devices`, `backend`, `mock`. On Mosquitto each role is a username with a password, on flespi the username is the role's ACL token and the password is empty. `devices` and `mock` may only publish `telemetry`, `status`, `event` and subscribe to `cmd`. `backend` may only publish `cmd` and subscribe to `telemetry`, `status`, `event`. No anonymous access. flespi tokens expire on 14 Dec 2026 |
| Client ID | Equal to `deviceId` (`eye-01`, `mock-03`), backend uses `backend`. Must be unique, a second connection with the same ID kicks out the first one |
| Secrets | Tokens are never in the repo, never in a public Velxio project and never in the team chat. The team lead hands them out in person. Backend and mock-devices read them from `.env` (`MQTT_USERNAME`, `MQTT_PASSWORD`, for flespi the token goes into `MQTT_USERNAME`). Firmware gets it from `main/secrets.h`, which is in `.gitignore`. The token ends up inside the built `.bin`, so a `.bin` with a real token is never committed or shared. The `.bin` in the repo is built with an empty token. If the devices token still leaks, the ACL limits the damage. It can send fake telemetry and read commands, but it cannot read `event`, so it never sees photos, and it cannot send commands. If a token leaks, the team lead deletes it in the flespi panel and creates a new one |
| Firmware | ESP-IDF 5.5.4, built outside Velxio (locally or in the `espressif/idf` Docker image) and loaded into Velxio as a `.bin` with File → Upload firmware. Velxio does not rewrite uploaded binaries, so the Wi-Fi SSID `Velxio-GUEST` (no password) is set in the firmware. MQTT client is `esp-mqtt` from ESP-IDF. People detection is ESP-DL `pedestrian_detect` (model Pico S8 v1), built with `VELXIO_SCALAR=ON` for the emulator and `OFF` for a real board |
| Topic prefix | `aau-hack-ping_india/` (team name `$ ping india` without `$`, because `$` at the start of a topic is reserved for broker system topics) |
| Photos | Go through the broker inside `check_result` (see 4.3) |
| Payload | JSON, UTF-8, one object per message |
| Version | every message has `"v": 1` |
| QoS | 0 everywhere |
| Retained | only `status` messages |
| Time | devices send no timestamps. The backend uses the time it received the message |

## 2. Identifiers

| Name | Format | Example | Who defines it |
|---|---|---|---|
| `roomId` | lowercase letters, digits and `-` only (no dots, no slashes) | `a-2-14` | Backend room list. The device gets it from its config |
| `deviceId` | lowercase letters, digits and `-` | `eye-01`, `mock-03` | Device config |

The device does not know the room type (bookable or open). Only the backend knows it. One firmware works for every room.

## 3. Topics

| Topic | Direction | When |
|---|---|---|
| `aau-hack-ping_india/rooms/{roomId}/telemetry` | device → backend | every 10 s |
| `aau-hack-ping_india/rooms/{roomId}/status` | device → backend | on connect, and as MQTT last will |
| `aau-hack-ping_india/rooms/{roomId}/cmd` | backend → device | when the backend needs something |
| `aau-hack-ping_india/rooms/{roomId}/event` | device → backend | as a reply to a command |

Devices subscribe only to their own `cmd` topic. The backend subscribes to `aau-hack-ping_india/rooms/+/telemetry`, `.../+/status` and `.../+/event`.

## 4. Messages from the device

### 4.1 telemetry

Sent every 10 s. Small, about 100 bytes. One people detection takes about 4.7 s in Velxio (scalar mode), so 10 s leaves room for audio and MQTT.

```json
{ "v": 1, "deviceId": "eye-01", "people": 2, "noise": 48.5, "hum": 0.12 }
```

| Field | Type | Required | Meaning |
|---|---|---|---|
| `v` | int | yes | Always `1` |
| `deviceId` | string | yes | Who sent it |
| `people` | int | yes | Number of people found by the detector in the last frame. The backend turns it into `busy` (open rooms) or `occupied` (bookable rooms), see API.md |
| `noise` | number | yes | Relative noise level in dB (not calibrated, good for comparing rooms) |
| `hum` | number 0-1 | yes | Share of audio energy in the projector fan band. High value means a fan is running |

### 4.2 status

Sent with retained flag. On connect the device publishes `online`. The same topic with `offline` is set as the MQTT last will, so the broker publishes it if the device disappears.

```json
{ "v": 1, "deviceId": "eye-01", "state": "online", "fw": "0.3.0" }
```

| Field | Type | Meaning |
|---|---|---|
| `state` | `"online"` or `"offline"` | Device state |
| `fw` | string | Firmware version, for debugging |

### 4.3 event: check_result

The only event in v1. Sent as a reply to `run_check`, within 30 s.

```json
{
  "v": 1,
  "deviceId": "eye-01",
  "type": "check_result",
  "requestId": "chk-1042",
  "status": "ok",
  "people": 0,
  "noise": 31.0,
  "hum": 0.64,
  "brightness": 182,
  "photo": { "format": "jpeg", "width": 640, "height": 480, "data": "<base64>" }
}
```

| Field | Type | Meaning |
|---|---|---|
| `type` | `"check_result"` | Event type |
| `requestId` | string | Copied from the command |
| `status` | `"ok"`, `"occupied"`, `"error"` | `ok` = photo taken. `occupied` = the device sees a person, so no photo was taken. `error` = camera or other failure |
| `people`, `noise`, `hum` | as in telemetry | Values at the moment of the check |
| `brightness` | int 0-255 | Mean brightness of the frame (lights on or off) |
| `photo` | object or omitted | Only when `status` is `ok`. JPEG 640x480, base64 in `data` |

**Photo size.** 640x480, encoded with `frame2jpg` at quality 85. Measured in Velxio: about 28 KB JPEG, about 37 KB as a whole `check_result` (quality 70 gives about 25 KB). Do not go near 100, the size grows fast and the model gains nothing. Velxio feeds the emulated camera from the webcam as 320x240 JPEG at quality 0.6 (checked in the page), so in the emulator the 640x480 frame is an upscaled 320x240 and small items are hard to see. For the demo use big items (laptop, backpack, bottle) in front of the webcam, and let mock-devices send real 640x480 room photos for the item check. YOLO on the backend works at 640 px, so a bigger frame would not help it. If we ever need more than about 64 KB, split the JPEG bytes into several `check_result` messages with `part` and `total` and join the bytes on the backend, do not split the image itself. The MQTT client on the device needs a buffer big enough for one message (in `esp-mqtt` set `buffer.size` and `buffer.out_size` to 64 KB). The backend keeps the photo only until it is processed and the item is picked up, then deletes it.

**Privacy rule on the device.** If the people detector on the device sees a person, it never takes or sends a photo. It answers `status: "occupied"`. This holds even if the backend asks by mistake.

## 5. Messages from the backend

### 5.1 cmd: run_check

Ask the device to check the empty room and send a photo.

```json
{ "v": 1, "cmd": "run_check", "requestId": "chk-1042" }
```

`requestId` is unique per check. The backend repeats the command if no `check_result` arrives within 30 s, at most 3 times.

### 5.2 cmd: display

Show text on the device screen. The device shows it as it is and does not interpret it.

```json
{ "v": 1, "cmd": "display", "lines": ["2.14 BOOKED", "until 15:00", "Camera: counting only"] }
```

| Field | Type | Limits |
|---|---|---|
| `lines` | array of strings | At most 4 lines, at most 20 characters each |

Until the first `display` command arrives, the device shows `Camera: counting only`.

## 6. Who decides what

| Decision | Who |
|---|---|
| People count, noise, hum, brightness | Device |
| Occupancy level `busy`, `occupied` | Backend, from `people` |
| Room is empty (for example `people` is 0 for 60 s in a row) | Backend |
| No-show, early leave, short break, overstay | Backend |
| When to run a check | Backend (sends `run_check`) |
| What is in the photo (items, mess compared with the clean baseline, lights, projector screen) | Backend |
| Who gets which notification | Backend |
| What text the screen shows | Backend (sends `display`) |

The device knows nothing about bookings, users or room types.

## 7. Example flow: check after a booking ends

1. The booking for `a-2-14` ends at 15:00.
2. From 15:00 the backend sees `people: 0` in telemetry for 60 s.
3. The backend sends `run_check` with `requestId: "chk-1042"`.
4. The device checks its own model, sees nobody, takes a photo and sends `check_result` with `status: "ok"`.
5. The backend runs its model on the photo, finds a laptop and a lit projector screen, and reads `hum: 0.64` as a running fan.
6. The backend notifies the booker about the laptop and staff about the projector, marks the room free and sends `display` with `a-2-14 FREE`.

## 8. mock-devices

The mock-devices script is a separate program next to the backend. It pretends to be several devices and follows this contract exactly: it publishes `status` and `telemetry`, listens to `cmd`, answers `run_check` with a stored photo and prints `display` text to the console. The backend must not be able to tell a mock from a real device.

## 9. Open questions

| Question | Owner | Decide by |
|---|---|---|

**Tested in Velxio on 28 Nov (ESP32-S3-EYE, devices token).** Login to `mqtt.flespi.io:1883` works. `check_result` messages of 20, 40 and 64 KB go out in about 0.4, 0.7 and 1 s and the connection stays alive. A `cmd` sent with the devices token is dropped. flespi answers a forbidden subscribe (devices to `event`) with "granted" but then delivers nothing, so do not rely on SUBACK codes, check delivery instead. A subscriber on `aau-hack-ping_india/#` in flespi MQTT Board received `status`, `telemetry` and `event` from the board, the 64 KB `check_result` arrived complete, no `cmd` showed up, and the last will `offline` was published after the board disconnected. Photos up to 64 KB through flespi are confirmed. A real 640x480 webcam frame (q70, 25 KB message) also arrived complete.

**People detector tested in Velxio on 28 Nov.** ESP-DL `pedestrian_detect` (Pico S8 v1, scalar build) found 3 people on the reference photo with the same boxes and scores as the CPU reference, and the input and all six output CRCs matched it bit for bit. One detection takes about 4.7 s, about 6.5 MB PSRAM stays free.

The flespi free plan allows 50 MQTT sessions and 100 MiB retained storage (seen in our panel). We need about 8 (2 devices, mock-devices, backend, a few debug clients).

**Broker switch.** The final broker is our own Mosquitto (see Broker in section 1). Topics, payloads and access rules stay the same, only host and login change. Before switching, run `tools/broker-test` against it and check that every forbidden action is still blocked. flespi stays configured as the fallback.

**Production notes (for the pitch, not built).** TLS on every connection (flespi supports it on port 8883, only the Velxio emulator cannot do it), one token per device restricted to its own room topic, flash encryption on the devices.

## 10. Changing the contract

1. Say it in the team chat first.
2. If a field changes meaning or disappears, raise `v` to 2.
3. Update this file in the same commit.
