# Backend

Python 3.11, FastAPI, SQLAlchemy, Postgres, paho-mqtt. API in [docs/API.md](../context/API.md), device messages in [docs/CONTRACT.md](../context/CONTRACT.md), room check in [docs/MESS_CHECK.md](../context/MESS_CHECK.md).

## Run

```sh
docker compose up -d db                 # from the repo root
cd backend
python -m venv .venv && . .venv/bin/activate
pip install -e ".[dev]"
uvicorn app.main:app --reload --port 8000
```

Settings come from the root `.env` (see `.env.example`). `MQTT_ENABLED=false` runs without a broker, `VISION_ENABLED=false` without the models.

## Layout

| Path | What |
|---|---|
| `app/main.py` | App, startup: tables and seed, vision worker, MQTT |
| `app/api/` | REST routes. Plain `def`, FastAPI runs them in its thread pool |
| `app/mqtt/client.py` | flespi link. Telemetry and status go to `room_live`, `check_result` photos go to the vision queue |
| `app/domain/rooms.py` | Room state for the web app, computed on every request |
| `app/domain/lifecycle.py` | Background loop every 5 s: booking states, no-show, left early, overstay, when to start a room check, extension offer, device screen |
| `app/domain/bookings.py` | Booking rules: grid, limits, cancel, end, extend. `ApiError` from `app/domain/errors.py` becomes the API error format |
| `app/domain/checks.py` | `run_check` requests, the single vision worker thread and its queue, notifications after a check |
| `app/vision/` | Room check models. Only `load_models`, `analyze_baseline`, `run_check` are used outside |
| `app/db/` | Tables, the no-overlap rule for bookings, seed from `shared/rooms.json` |

## Tests

```sh
pytest
```

Tests need the Postgres from docker compose and are skipped without it. They use a fake vision module.

## Done so far

- Tables, seed, bookings can not overlap (database rule)
- MQTT telemetry, status, check_result
- `GET /api/health`, `GET /api/users`, `GET /api/rooms/state`, `GET /api/rooms/:id`, `POST /api/rooms/:id/baseline`
- Bookings: `GET /api/bookings?mine=true`, `POST /api/bookings`, `DELETE /api/bookings/:id`, `POST /api/bookings/:id/end`, `POST /api/bookings/:id/extend`, `GET /api/rooms/:id/bookings`. Limits in `app/config.py`
- Vision queue: baseline and check tasks, notifications to the booker and staff
- Lifecycle loop (`app/domain/lifecycle.py`) and `run_check` resend. Timers in `app/config.py`, `DEMO_MODE=true` makes them short
- `GET /api/notifications`, `POST /api/notifications/:id/read`, `GET /api/notifications/:id/image`
- Reliability score per user (`app/domain/reliability.py`), in `GET /api/users`
- `POST /api/demo/reset` with `DEMO_MODE=true`

## Next

- Reliability history and appeals, forecast, chat assistant
