# Campus Room Assistant

A web app with a live campus map: it shows which rooms are free right now, books small group rooms, releases bookings nobody shows up for, and checks the room after each booking for forgotten items and mess.

Team `$ ping india`, AAU AI Hackathon 2026, Infineon challenge.

## Problem

- Rooms are booked, but nobody comes. The room stays empty while others look for a place.
- Students do not know where there is a free or quiet place right now, so they walk from room to room.
- People leave laptops, phones and backpacks behind.
- Groups leave cups, bottles and paper on the table.
- Facility staff learn about all of this late, usually from the next group.

The app is for **students** (find, book and use a room) and **staff** (keep rooms tidy, react to problems).

## What it does

- **Live map.** Floor plans with every room in a colour for its state: free, booked, in use, being checked, offline. Open study rooms show how busy and how loud they are.
- **Booking with check-in.** 30-minute slots, up to 4 hours. The room device sees people and checks the booking in by itself. Nobody within 15 minutes: the booking is released (no-show).
- **Room check after a booking.** The device takes a photo of the empty room. The backend compares it with a clean photo of the same room. Forgotten items go to the booker as a photo crop. Mess goes to staff with an annotated photo.
- **Reliability score.** 0-100 per student, private. On time +2, left early or overstay -5, no-show -15.
- **Room finder assistant.** "Quiet room for 4 at 15:00 for an hour": an LLM suggests up to 3 rooms from live data, each with Show on map and Book.
- **Device screen text.** The backend sends each room device its state as text (`FREE`, `BOOKED until 10:00`, `CHECKING`, an offer to extend). The current firmware prints it to the serial log, the board LCD shows the camera preview.

## Architecture

```mermaid
flowchart LR
  EYE["ESP32-S3-EYE<br/>in Velxio"] <-->|MQTT| BR[("flespi<br/>MQTT broker")]
  MOCK["mock-devices<br/>5 simulated rooms"] <-->|MQTT| BR
  BR <-->|MQTT| BE["Backend<br/>FastAPI"]
  BE --- DB[("PostgreSQL")]
  BE --- VW["Vision worker<br/>YOLO26 + YOLOE-26"]
  BE -->|HTTPS| LLM["LLM API<br/>Groq"]
  WEB["Web app<br/>React + nginx"] -->|REST /api| BE
```

Each room has one device. It counts people on the board and measures noise, and sends only numbers. Device and backend never talk directly: both connect out to an MQTT broker, which routes messages by topic. The backend holds all the logic (room state, bookings, no-shows, score, room checks, notifications) and serves a REST API to the web app. Details in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Device, backend, simulated

| Where | What runs there |
|---|---|
| Device (ESP32-S3-EYE in the Velxio simulator) | Camera, people count with ESP-DL on the board, noise from the microphone, the privacy rule (no photo while people are in the room), the photo for a room check |
| Backend (Docker on a laptop) | Room state, bookings and their lifecycle, reliability score, room check models, notifications, the assistant, REST API |
| Simulated or external | The laptop webcam is the board camera in Velxio. Five more rooms come from `mock-devices`. The broker is flespi in the cloud. The assistant LLM is Groq (local Ollama is an option) |

## Quick start

### 1. What you need

- Docker Desktop
- About 10 GB free disk space
- Internet on the first start: the room check models (about 400 MB) are downloaded into a Docker volume

### 2. Get the code

```sh
git clone <repo url>
cd aau-hackathon
cp .env.example .env
```

### 3. MQTT broker

There are **no broker keys in this repo**: not in the code, not in scripts, not in the firmware. Everyone uses their own.

We use [flespi](https://flespi.io): host `mqtt.flespi.io`, port `1883`, MQTT 3.1.1. The login is a flespi token, the password is empty.

1. Sign up at flespi.io.
2. In **Tokens**, create three ACL tokens: `backend`, `devices`, `mock`. Give each one only its topics under `aau-hack-ping_india/rooms/+/...`, as in the role table in [docs/COMMUNICATION.md](docs/COMMUNICATION.md#roles-and-access).
3. In `.env`: the `backend` token goes into `MQTT_USERNAME`, the `mock` token into `MOCK_MQTT_USERNAME`. The `devices` token goes only into the firmware (see Device below).

Any MQTT broker with username and password works, for example your own Mosquitto. Change `MQTT_HOST`, `MQTT_USERNAME` and `MQTT_PASSWORD` (and the `MOCK_` pair).

### 4. Assistant (optional)

Pick one:

- Your own Groq key from [console.groq.com](https://console.groq.com) in `LLM_API_KEY`.
- `ASSISTANT_ENABLED=false`: the rest of the app works without it.
- A local model: `docker compose --profile local-llm up -d`, then `LLM_BASE_URL=http://ollama:11434/v1`, `LLM_MODEL=qwen2.5:3b`, empty `LLM_API_KEY`. Needs about 10 GB more disk and is slow on CPU.

### 5. Start

```sh
docker compose up --build
```

| Address | What |
|---|---|
| http://localhost:5173 | Web app |
| http://localhost:8000/docs | API docs (OpenAPI) |
| http://localhost:8090/rooms | mock-devices control (people, noise, photo) |

- `DEMO_MODE=true` in `.env` makes the timers short (2 min no-show, 10 s empty room before the check), so a whole booking fits into a few minutes. The header then has a **Reset demo** button.
- **Phone in the same network:** open `http://<laptop IP>:5173`. The web container forwards `/api` to the backend, so nothing else is needed (allow port 5173 in the firewall if asked).
- **Without a board** the system runs on mock-devices only. Set `MOCK_ROOMS=` (empty) to simulate all 6 rooms. With a board, leave its room (`a-2-14`) out of `MOCK_ROOMS`.
- Pick the demo user in the header menu, or with `?user=u-anna`, `?user=u-ben`, `?user=u-staff` in the URL.

## Device (firmware)

The [six firmware milestones](firmware/esp32-s3-eye-milestones/README.md) provide standalone ESP-IDF projects and merged images with empty credentials. To run with MQTT authentication, put your `devices` token into a local secrets header as described in [docs/FIRMWARE.md](docs/FIRMWARE.md#secrets). See [firmware/README.md](firmware/README.md) for where to start.

A firmware image built with a real token is a secret too. Do not commit or share it.

## Security notes

- Secrets live only in `.env` (backend, mock-devices, assistant) and the local firmware secrets header. Both are in `.gitignore`.
- Every broker client has its own token with ACL rules. A leaked `devices` token can send fake telemetry, but cannot read photos and cannot send commands.
- The device never takes a photo while it sees people. Photos are only of empty rooms.
- The demo has no login: the user is picked in the UI and sent as `X-User-Id`. Real use needs university SSO (see Limitations).

## Documentation

| File | What |
|---|---|
| [docs/README.md](docs/README.md) | Where to start and in which order to read |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Components, data flow, what the device and the backend decide, privacy |
| [docs/COMMUNICATION.md](docs/COMMUNICATION.md) | Broker, topics, roles, connection life cycle, timings, sequence diagrams, what we worked around |
| [docs/CONTRACT.md](docs/CONTRACT.md) | Exact MQTT messages between device and backend |
| [docs/API.md](docs/API.md) | REST endpoints of the backend, fields and error codes |
| [docs/USER_FLOW.md](docs/USER_FLOW.md) | Student and staff flows, booking state machine, timers, score, room states |
| [docs/ROOM_CHECK.md](docs/ROOM_CHECK.md) | Room check after a booking: baseline, models, scoring, notifications |
| [docs/MODELS.md](docs/MODELS.md) | Every model: on the device, room check, assistant |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Key decisions with context, options and consequences |
| [docs/OPERATIONS.md](docs/OPERATIONS.md) | Configuration, tokens, demo preparation, logs, common problems |
| [docs/FIRMWARE.md](docs/FIRMWARE.md) | Firmware of the ESP32-S3-EYE |
| [docs/dev-notes/](docs/dev-notes/) | Vision review, network and broker tests in Velxio |

## Limitations and next steps

| Now | Next step |
|---|---|
| One real board (in a simulator), five simulated rooms | Real boards in real rooms |
| flespi cloud broker, plain TCP (Velxio cannot do TLS) | Own Mosquitto with the same roles, TLS on port 8883 on real hardware |
| No login, demo users | University SSO, adapter to the existing booking system |
| Room check: forgotten items and mess | Planned: projector left on (fan hum from the microphone, bright screen), lights left on (frame brightness) |
| The score only goes up and down | Planned: appeals, a lower booking limit after repeated no-shows |
| Live state only | Planned: occupancy forecast from history |
| Polling every 5 s | Push updates (WebSocket) |
| Small items are hard to see in the 640x480 frame | A better camera angle, a second baseline per lighting condition |
