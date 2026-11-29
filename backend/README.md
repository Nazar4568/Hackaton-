# Backend

Python 3.11, FastAPI, SQLAlchemy, PostgreSQL, paho-mqtt. What it does: [docs/ARCHITECTURE.md](../docs/ARCHITECTURE.md). Endpoints: [docs/API.md](../docs/API.md). Device messages: [docs/CONTRACT.md](../docs/CONTRACT.md).

## Run without Docker

```sh
docker compose up -d db                 # from the repo root, only the database
cd backend
python -m venv .venv && . .venv/bin/activate
pip install -e ".[dev]"                 # add ",vision" for the room check models
uvicorn app.main:app --reload --port 8000
```

Settings come from the root `.env`. `MQTT_ENABLED=false` runs without a broker, `VISION_ENABLED=false` without the models.

## Layout

| Path | What |
|---|---|
| `app/main.py` | App and startup: tables and seed, vision worker, lifecycle loop, MQTT |
| `app/config.py` | All settings, timers and score values, demo timers |
| `app/api/` | REST routes. Plain `def`, FastAPI runs them in its thread pool |
| `app/mqtt/client.py` | Broker link. Telemetry and status go to `room_live`, `check_result` photos go to the vision queue |
| `app/domain/rooms.py` | Room state, computed on every request |
| `app/domain/lifecycle.py` | Loop every 5 s: booking states, no-show, left early, overstay, room check start, extension offer, device screen |
| `app/domain/bookings.py` | Booking rules: grid, limits, cancel, end, extend |
| `app/domain/checks.py` | `run_check` requests and resend, the vision worker thread and its queue, notifications after a check |
| `app/domain/reliability.py` | Score changes per outcome |
| `app/assistant/` | Room finder: `prompt.py`, `context.py`, `client.py` (OpenAI-compatible API), `service.py` (validation) |
| `app/vision/` | Room check models, see [app/vision/README.md](app/vision/README.md) |
| `app/db/` | Tables, the no-overlap constraint, seed from `shared/rooms.json` |

## Tests

```sh
pytest tests/backend      # needs the Postgres from docker compose, skipped without it, uses a fake vision module
pytest tests/vision       # needs the vision extra and fixture photos, see app/vision/README.md
```
