# Smart Campus Room Assistant

Campus map with live room state. Bookable rooms get no-show release and a room check after every booking (forgotten items, mess, projector, lights). Open rooms show how many people are there and how loud it is. Room devices are ESP32-S3-EYE boards running in the Velxio simulator, talking MQTT to the backend.

Team `$ ping india`, AAU AI Hackathon 2026, Infineon challenge.

## Repository

| Folder | What |
|---|---|
| `context/` | **Temporary.** Latest working versions of all project documents, shared by the team and our coding agents. Start here, see [context/README.md](context/README.md) |
| `docs/` | Stable documents. Updated from `context/` at feature freeze |
| `shared/` | `rooms.json`, the single list of floors and rooms, used by the web app and the backend |
| `backend/` | Python, FastAPI. Bookings, room state, notifications, room check models (`app/vision`), chat assistant |
| `web/` | React web app with floor maps |
| `mock-devices/` | Script that pretends to be room devices, follows [CONTRACT.md](docs/CONTRACT.md) |
| `firmware/` | ESP-IDF firmware for ESP32-S3-EYE |
| `tools/` | Test sketches for Velxio and a broker test |

## Project status (temporary, 28 Nov 20:00)

### Done

- Concept, development flow, device contract (MQTT), REST API, room check spec. Latest versions in `context/`.
- Broker: flespi with three ACL tokens. Tested from Velxio: login, access rules, photos up to 64 KB, a real 640x480 frame arrives complete.
- People detection on the device: ESP-DL `pedestrian_detect` runs in Velxio and matches the CPU reference bit for bit.
- Firmware build (`firmware/release/firmware.bin`): 640x480 capture every 15 s, people count on the device, noise and hum on the second core, LCD preview, `[RESULT]` line on Serial. No network yet.
- Backend skeleton: tables and seed, overlapping bookings refused by the database, MQTT ingest, `GET /api/rooms/state`, `GET /api/rooms/:id`, baseline endpoint, vision worker thread with a queue, tests.
- Vision module delivered (YOLO26 m and l plus YOLOE-26). On CPU about 2.4 s per room check.

### In progress

- Firmware: MQTT (telemetry, status with last will, `run_check` photo, `display`) on top of the current build.
- Vision: fixes from [context/VISION_REVIEW.md](context/VISION_REVIEW.md) and integration into the backend.
- Backend: booking endpoints, lifecycle loop (check-in, no-show release, room check after 60 s empty, resend `run_check`).
- Frontend skeleton: floor map and room panel.

### Planned

- mock-devices for 3-4 extra rooms.
- Notification endpoints, reliability score, forecast, chat assistant.
- One-command start with docker compose, Docker build for the firmware.
- Demo script, backup video of the demo, pitch.

### Open questions

- The firmware counts people only in the 224x224 center of the 640x480 frame, so people at the edges are missed. Decide between the center crop and scaling the whole frame down.
- Telemetry interval: the contract says 10 s, the firmware runs every 15 s. Align one of them.
- Untidy threshold: one cup currently makes a room "untidy" (see VISION_REVIEW.md).

## Contracts

| Between | Document |
|---|---|
| Devices and backend (MQTT) | [context/CONTRACT.md](context/CONTRACT.md) |
| Backend and web app (REST) | [context/API.md](context/API.md) |
| Room check | [context/MESS_CHECK.md](context/MESS_CHECK.md) |

## Run locally

```sh
cp .env.example .env          # fill in MQTT_USERNAME and MQTT_PASSWORD
docker compose up -d db       # Postgres
cd backend
python -m venv .venv && . .venv/bin/activate
pip install -e ".[dev]"
uvicorn app.main:app --reload --port 8000
```

Open http://localhost:8000/docs for the API.

## Secrets

Broker tokens live only in `.env` and `firmware/main/secrets.h`. Both are in `.gitignore`. Never put a token into the repo, a public Velxio project or the group chat.
