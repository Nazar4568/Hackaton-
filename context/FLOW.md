# Development flow

How we build the Smart Campus Room Assistant during the hackathon. Who does what, in which order, and what depends on what.
Details of the device messages are in [CONTRACT.md](CONTRACT.md). The idea is in [CONCEPT.md](CONCEPT.md), the models in [MODELS.md](MODELS.md).

## Status

Transport is tested and working. Velxio ESP32-S3-EYE talks to the flespi broker, access rules hold, and a real 640x480 photo arrives complete. The ESP-DL people detector runs in Velxio and matches the CPU reference bit for bit (see CONTRACT.md, section 9).

Firmware is ESP-IDF 5.5.4, built outside Velxio and uploaded as a `.bin`. The Velxio Arduino build server is no longer used.

Current firmware (`firmware/release/firmware.bin`, details in FIRMWARE.md) captures 640x480 every 15 s, counts people on the device, measures noise and hum on the second core and prints a `[RESULT]` line. It does not use the network yet, so MQTT (telemetry, status, `run_check`, `display`) is the next firmware step.

The vision module is delivered, the open fixes are in VISION_REVIEW.md.

## Roles

| Who | Owns |
|---|---|
| Yaroslav-K | Backend core and integration, API contract, broker (flespi now, own Mosquitto later), repo and docs, frontend skeleton |
| Nikita | Firmware (ESP-IDF), mock-devices |
| Nazar | Vision module in the backend (`backend/app/vision`), sound recognition |
| Yaroslav-N (from the evening) | Chat assistant, occupancy forecast |
| Whoever is free | Frontend features on top of the skeleton |

## Two contracts

| Contract | Between | File | Status |
|---|---|---|---|
| Device contract | devices and mock-devices ↔ backend (MQTT) | CONTRACT.md | Done, tested |
| API contract | backend ↔ frontend and chat assistant (REST) | API.md | Done |

The API contract lists rooms and floors, room state, bookings and notifications with example JSON. With it the frontend and the assistant work on stubs and do not wait for the backend.

## Phase 1, until ~17:30. Skeletons, everyone in parallel

| Task | Owner | Done when |
|---|---|---|
| Backend repo (Python, FastAPI), Postgres, flespi subscriber that stores telemetry and status, room seed from `shared/rooms.json`, first endpoints from API.md | Yaroslav-K | Telemetry from the board shows up in the database and in `GET /api/rooms/state` |
| Firmware on top of the ESP-DL smoke test: camera instead of the embedded photo, people detector on each frame, mic (`noise`, `hum`), `esp-mqtt` with last will and `status`, telemetry every 10 s (`people`, `noise`, `hum`), `run_check` (`occupied` if people, else JPEG q85), `display`, Wi-Fi `Velxio-GUEST`, token from `main/secrets.h` | Nikita | An uploaded `.bin` appears in flespi MQTT Board with all four message types |
| Docker build of the firmware with the `espressif/idf` image (same ESP-IDF 5.5.4), one command that outputs the `.bin` | Nikita | Anyone with Docker can rebuild the `.bin` |
| mock-devices: Python script for 4-5 rooms with realistic telemetry, answers `run_check` with stored 640x480 room photos | Nikita | Backend cannot tell mocks from the board |
| Vision module (`backend/app/vision`): `load_models`, `analyze_baseline`, `run_check` with YOLO26 m and l plus YOLOE-26 text prompts, CLI and pytest on photo pairs | Nazar | `python -m app.vision.cli baseline.jpg after.jpg` prints the JSON from MESS_CHECK.md |
| Frontend skeleton: floor map in SVG, room cards on API stubs | Yaroslav-K | Map with rooms renders from stub data |

## Phase 2, ~17:30-22:00. Base version works end to end

| Task | Owner |
|---|---|
| Booking logic: create, check-in from `occupied`, no-show auto-release | Yaroslav-K |
| Behaviour cases (on time, left early, short break, overstay) and their effect on the reliability score | Yaroslav-K |
| Room check after a booking: backend sends `run_check`, gets the photo, puts a task into the vision queue, sends notifications (booker for items, staff for projector, lights, mess) | Yaroslav-K, Nazar |
| Room check pipeline (see MESS_CHECK.md): clean baseline per room, YOLO26 m and l plus YOLOE-26 with text prompts, merge, keep only objects new against the baseline, items to the booker, mess to the booker (soft, no rating change) and staff | Nazar (vision module), Yaroslav-K (queue thread, baseline endpoint, notifications) |
| Frontend: booking, notifications, live people count and noise for open rooms | Yaroslav-K, whoever is free |
| Firmware fixes found during integration | Nikita |

**Milestone ~22:00.** The full story works on one real board plus mocks: book a room, leave, forget a backpack, the booker gets a notification, staff gets one about the projector.

## Phase 3, evening and night. Extensions in priority order

1. Chat assistant: LLM with tools over our API (Yaroslav-N)
2. Occupancy forecast from generated history (Yaroslav-N or whoever is free)
3. Reliability score with appeal in the UI (Yaroslav-K)
4. Sound type recognition (Nazar), only if time is left

## Phase 4, Sunday morning. Freeze

- Feature freeze, only fixes after it
- Demo script and a recorded backup video of the demo, in case Velxio or flespi fail on stage
- Own broker: Mosquitto in Docker on a cloud VM with the same three roles and ACL as on flespi (Saturday night, Yaroslav-K). Then switch backend, mock-devices and firmware to it, flespi stays as fallback
- docker-compose with a local Mosquitto, backend, frontend and mock-devices, so the project starts with one command without any cloud account
- README, CONCEPT, MODELS, CONTRACT, API in their final state
- Pitch

## Vertical slices (from 28 Nov, 23:00)

We build in slices. Each slice goes through API, domain and web app together.

| Slice | Content | State |
|---|---|---|
| 1. Skeleton | docker compose with db, backend, web, mock-devices. Web app lists rooms with live state | Done |
| 2. Bookings | All booking endpoints, `GET /api/rooms/:id/bookings`, `POST /api/bookings/:id/extend`. Web app: user switcher, booking form, my bookings with cancel, "I am leaving now" and "Extend +30 min" | Done |
| 3. Lifecycle loop | Background thread: scheduled to active, check-in, no-show release, left early, overstay, room check after 60 s empty with `run_check` resend, `extend_offer` 5 min before the end (notification plus `display`), notifications in the web app with the extend button, staff baseline button | Done |
| 4. Reliability and demo reset | Score from outcomes in `GET /api/users` and the header, points in `released` and `item_left`, `POST /api/demo/reset` | Done |
| 5. UI | Floor maps, room panel, booking, room finder assistant (local model in Ollama), active booking strip, notifications, profile, staff view, mobile | In progress |

## Dependencies to watch

| If this is late | It blocks | Fallback |
|---|---|---|
| `run_check` in firmware | Room check on the board | mock-devices answer `run_check` |
| Vision module | Notifications about items and mess | Backend returns fixed findings for a test photo |
| Camera in the ESP-IDF firmware | Live people count on the board | Smoke test with the embedded photo plus mock-devices |
| Backend | Frontend, assistant | Both run on stubs from API.md |

## Demo notes

- Velxio feeds the emulated camera with 320x240 frames, so in front of the webcam we use big items (laptop, backpack, bottle).
- For the item check, the board and the mocks can send stored real 640x480 room photos. On the pitch we say this openly. On real hardware the frame is taken live.

## Rules

- Secrets only in `.env` and `main/secrets.h`, never in the repo, never in the group chat. A `.bin` built with a real token is a secret too
- Any change to CONTRACT.md or API.md is announced in the chat first
- Code comments in English
