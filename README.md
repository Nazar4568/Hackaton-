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

## Project status (temporary, 29 Nov 01:30)

### Done

- Concept, development flow, device contract (MQTT), REST API, room check spec. Latest versions in `context/`.
- Broker: flespi with three ACL tokens. Tested from Velxio: login, access rules, photos up to 64 KB, a real 640x480 frame arrives complete.
- People detection on the device: ESP-DL `pedestrian_detect` runs in Velxio and matches the CPU reference bit for bit.
- Firmware build (`firmware/release/firmware.bin`): 640x480 capture every 15 s, people count on the device, noise and hum on the second core, LCD preview, `[RESULT]` line on Serial. No network yet.
- Backend skeleton: tables and seed, overlapping bookings refused by the database, MQTT ingest, `GET /api/rooms/state`, `GET /api/rooms/:id`, baseline endpoint, vision worker thread with a queue, tests.
- Vision module delivered (YOLO26 m and l plus YOLOE-26). On CPU about 2.4 s per room check. Merged into the backend, fixes from VISION_REVIEW.md done.
- All services start with `docker compose up --build`: Postgres, backend, web app, mock-devices. Broker is flespi from `.env`. Checked end to end: backend connects to MQTT, 6 mock rooms show up online with their values, a changed people count shows up in the web app at the next 5 s poll, a stopped or killed mock turns its rooms offline at once.
- mock-devices: 6 rooms in one process, per the contract (status with last will, telemetry every 10 s, `run_check` with a stored photo, `display` to the log). Values change at run time over HTTP on port 8090.
- Web app skeleton: React, Vite, TypeScript. One page with the room list from `GET /api/rooms/state`, polled every 5 s.
- Room finder assistant: `POST /api/assistant`, any OpenAI-compatible LLM from `.env` (Groq `openai/gpt-oss-120b` by default, local Ollama optional with the `local-llm` profile). Search field above the map, results in the side panel. Never suggests a room that does not exist.
- Web app UI (branch `ui`): floor maps from `shared/floorplan.json` with state colours, zoom and legend; room panel with booking; room finder; active booking strip with the room check result; My bookings; notifications with item crops and annotated photos; profile with reliability ring and history; staff Needs attention and clean baseline; mobile layout.
- Reliability score (minimal): start 100, on time +2 (at most 100), left early -5, overstay -5, no-show -15. Shown in `GET /api/users` and next to the user switcher. `released` and `item_left` say how many points were taken.
- Demo reset: `POST /api/demo/reset` and a header button, only with `DEMO_MODE=true`. Clears bookings, checks, notifications and scores, keeps baselines.
- Lifecycle (slice 3): background loop every 5 s. Scheduled to active, check-in, no-show release with a `released` notification, short break, left early, overstay, room check after an empty room with `run_check` resend (3 tries) and retry after `occupied`, skip when the next booking is in the room, extension offer before the end, device screen (`display`) on every state change. All timers in `backend/app/config.py`, `DEMO_MODE=true` makes them short. Notifications API and panel in the web app (item crops, staff mess with the annotated photo, Extend button), staff button "Set clean baseline". Checked end to end with mock-devices and the real vision models in Docker.
- Bookings (slice 2): create, my bookings, cancel, "I am leaving now", extend by 30 min, taken slots of a room. Overlaps are refused by the database and returned as `409 slot_taken`. Web app: user switcher, booking form, my bookings with Cancel, Extend +30 min and I am leaving now. Checked against the running stack with curl and in a browser.

### In progress

- Firmware: MQTT (telemetry, status with last will, `run_check` photo, `display`) on top of the current build.
- Frontend: floor map and room panel on top of the skeleton.

### Planned

- Real room photos for mock-devices (`mock-devices/photos/<roomId>/clean.jpg` and `after.jpg`, 640x480, below 45 KB). Without them `run_check` answers `error`.
- Reliability history and appeals (`GET /api/me/reliability`, appeals).
- UI of the web app (floor maps, room panel).
- Forecast.
- Docker build for the firmware. Own Mosquitto in docker compose.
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

Everything in Docker:

```sh
cp .env.example .env          # fill in MQTT_USERNAME and MOCK_MQTT_USERNAME (flespi tokens, passwords empty)
docker compose up --build
```

| Service | URL |
|---|---|
| Web app | http://localhost:5173 |
| Backend API | http://localhost:8000/docs |
| mock-devices control | http://localhost:8090/rooms |

The backend image includes the room check models (CPU PyTorch, about 3 GB). The first start downloads the weights (about 400 MB) into the `vision-weights` volume. Without the models: `INSTALL_VISION=false` and `VISION_ENABLED=false` in `.env`. `DEMO_MODE=true` makes the booking timers short for a live demo.

Backend outside Docker, for development:

```sh
docker compose up -d db       # Postgres
cd backend
python -m venv .venv && . .venv/bin/activate
pip install -e ".[dev]"
uvicorn app.main:app --reload --port 8000
```

Open http://localhost:8000/docs for the API.

## Secrets

Broker tokens live only in `.env` and `firmware/main/secrets.h`. Both are in `.gitignore`. Never put a token into the repo, a public Velxio project or the group chat.
