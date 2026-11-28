# Smart Campus Room Assistant

Campus map with live room state. Bookable rooms get no-show release and a room check after every booking (forgotten items, mess, projector, lights). Open rooms show how many people are there and how loud it is. Room devices are ESP32-S3-EYE boards running in the Velxio simulator, talking MQTT to the backend.

Team `$ ping india`, AAU AI Hackathon 2026, Infineon challenge.

## Repository

| Folder | What |
|---|---|
| `docs/` | Concept, development flow, contracts and model notes. Start with [CONCEPT.md](docs/CONCEPT.md) |
| `shared/` | `rooms.json`, the single list of floors and rooms, used by the web app and the backend |
| `backend/` | Python, FastAPI. Bookings, room state, notifications, room check models (`app/vision`), chat assistant |
| `web/` | React web app with floor maps |
| `mock-devices/` | Script that pretends to be room devices, follows [CONTRACT.md](docs/CONTRACT.md) |
| `firmware/` | ESP-IDF firmware for ESP32-S3-EYE |
| `tools/` | Test sketches for Velxio and a broker test |

## Contracts

| Between | Document |
|---|---|
| Devices and backend (MQTT) | [docs/CONTRACT.md](docs/CONTRACT.md) |
| Backend and web app (REST) | [docs/API.md](docs/API.md) |
| Room check | [docs/MESS_CHECK.md](docs/MESS_CHECK.md) |

## Run locally

```sh
cp .env.example .env          # fill in MQTT_TOKEN
docker compose up -d db       # Postgres
cd backend
python -m venv .venv && . .venv/bin/activate
pip install -e ".[dev]"
uvicorn app.main:app --reload --port 8000
```

Open http://localhost:8000/docs for the API.

## Secrets

Broker tokens live only in `.env` and `firmware/main/secrets.h`. Both are in `.gitignore`. Never put a token into the repo, a public Velxio project or the group chat.
