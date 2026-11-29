# Operations

How to configure, run and debug the system. The short version is the Quick start in the [README](../README.md#quick-start).

## Services

| Service | Port | What |
|---|---|---|
| `web` | 5173 | nginx with the React app, forwards `/api` to the backend |
| `backend` | 8000 | FastAPI, MQTT client, lifecycle loop, vision worker, assistant. OpenAPI at `/docs` |
| `db` | 5432 | PostgreSQL 16, volume `db-data` |
| `mock-devices` | 8090 | Simulated room devices, HTTP control |
| `ollama` | 11434 | Only with `--profile local-llm`, volume `ollama-models` |

Volumes: `db-data` (database), `vision-weights` (room check models, about 400 MB).

## Configuration (`.env`)

Copy `.env.example` to `.env`. Never commit `.env`.

| Variable | Default | Meaning |
|---|---|---|
| `MQTT_HOST`, `MQTT_PORT` | `mqtt.flespi.io`, `1883` | Broker, shared by backend and mock-devices |
| `MQTT_USERNAME`, `MQTT_PASSWORD` | empty | Backend login. flespi: the `backend` token as username, empty password |
| `MQTT_CLIENT_ID` | `backend` | Must be unique on the broker |
| `TOPIC_PREFIX` | `aau-hack-ping_india` | Topic prefix |
| `MQTT_ENABLED` | `true` | `false` runs the backend without a broker |
| `MOCK_MQTT_USERNAME`, `MOCK_MQTT_PASSWORD` | empty | mock-devices login (`mock` token) |
| `MOCK_TELEMETRY_S` | `10` | Telemetry period of the mocks |
| `MOCK_HTTP_PORT` | `8090` | Mock control port |
| `MOCK_ROOMS` | all but `a-2-14` | Rooms to simulate. Empty means all 6. Never two devices for one room |
| `DEMO_MODE` | `false` | Short timers and the Reset demo button |
| `DATABASE_URL` | local Postgres | Set by docker compose for the container |
| `VISION_ENABLED`, `INSTALL_VISION` | `true` | `false` runs or builds the backend without the room check models |
| `VISION_TORCH_THREADS` | `0` | CPU threads for PyTorch, `0` = default |
| `VITE_API_URL` | empty | Leave empty, nginx forwards `/api`. Set only to point the app at another backend (build time) |
| `ASSISTANT_ENABLED` | `true` | `false` turns the assistant off |
| `LLM_BASE_URL`, `LLM_MODEL`, `LLM_API_KEY` | Groq, `openai/gpt-oss-120b`, empty | Any OpenAI-compatible chat API |
| `ASSISTANT_TIMEOUT_S` | `15` | LLM timeout |

All timers and score values from [USER_FLOW.md](USER_FLOW.md#timers) can be set too.

## Tokens

- **Where they live:** `.env` (backend, mock-devices, LLM key) and the local firmware secrets header (devices token, see [FIRMWARE.md](FIRMWARE.md#secrets)). Both are in `.gitignore`.
- **Never** in the repo, in a shared Velxio project, in chat or in screenshots. A firmware image built with a real token is a secret too.
- **Create your own flespi tokens:** sign up at flespi.io, open **Tokens**, create three tokens with ACL for MQTT:

| Token | Publish | Subscribe |
|---|---|---|
| `backend` | `aau-hack-ping_india/rooms/+/cmd` | `aau-hack-ping_india/rooms/+/telemetry`, `.../+/status`, `.../+/event` |
| `devices` | `.../+/telemetry`, `.../+/status`, `.../+/event` | `.../+/cmd` |
| `mock` | same as `devices` | same as `devices` |

  Set an expiry date. After it, the role cannot connect until a new token is set.
- **A token leaked:** delete it in the flespi panel, create a new one, put it into `.env` or `secrets.h`, rebuild the firmware if needed.
- **Check the access rules** with `tools/broker-test` (put the three tokens into its own `.env`, run `node broker-test.mjs`). It checks that every forbidden publish and subscribe delivers nothing.

## Run

```sh
docker compose up --build            # all services
docker compose up -d --build backend # rebuild one service
docker compose --profile local-llm up -d   # also start Ollama
```

The first start downloads the room check models into the volume, the backend log shows `vision models loaded` when they are ready.

**Phone:** open `http://<laptop IP>:5173` in the same network. On Windows allow inbound TCP 5173 for private networks if the page does not open.

## Demo preparation

1. `DEMO_MODE=true` in `.env`, restart the backend.
2. Start the board in Velxio, wait until room `a-2-14` turns from grey to green on the map. Leave `a-2-14` out of `MOCK_ROOMS`.
3. **Clean baseline:** fixed camera, empty and tidy table, the same light as during the demo. As staff, open the room and press **Set clean baseline**. For a mock room first select its clean photo: `curl -X POST "localhost:8090/rooms/a-2-15?photo=clean.jpg"`.
4. Before the booking ends put the items on the table (or select `after.jpg` for a mock room).
5. **Reset demo** in the header clears bookings, checks, notifications and scores. Baselines stay.

## Logs

```sh
docker compose logs -f backend
docker compose logs -f mock-devices
```

| Log line | Meaning |
|---|---|
| `MQTT connected and subscribed` | Backend is on the broker |
| `vision models loaded` | Room checks can run |
| `display a-2-14: A 2.14 \| FREE` | Screen text sent |
| `run_check che-... sent to a-2-14 (check)` | Room check requested |
| `check_result che-... from a-2-14: ok` | Photo arrived |
| `check che-... for a-2-14: 1 items, 0 mess, 0 unexplained, messScore 0` | Models done |
| `booking 12 released as no-show` | No-show |
| `LLM provider answered HTTP 429` | Assistant rate limited |

## Common problems

| Problem | Cause | What to do |
|---|---|---|
| `409 offline` on Set clean baseline | No message from the device for 30 s | Check the board in Velxio, its token and Wi-Fi |
| Room stays grey (offline) | No telemetry: wrong token, expired token, simulator stopped, two devices with one client id | Check `docker compose logs mock-devices`, the Velxio serial log, the token expiry |
| Baseline does not change, `baseline_failed` | The device sees people (`occupied`) | Empty the camera view, try again |
| Room check skipped, `baseline_missing` | No baseline for the room | Set one as staff |
| Room check stays `checking` | The room is not empty, or the device does not answer | It retries after `occupied`, after 3 unanswered tries it ends as `error` |
| Mess not reported | One mess object scores 25, the threshold is 50 | Expected. Two objects or a bigger change trigger it |
| Everything is "new" in the check | Camera moved or light changed since the baseline | Set the baseline again |
| First start is slow | Models are downloading (about 400 MB) | Wait for `vision models loaded` |
| `503 assistant_unavailable` | No or wrong `LLM_API_KEY`, rate limit, provider down | Check the key, wait, or set `ASSISTANT_ENABLED=false` |
| Phone cannot open the app | Firewall, or a guest Wi-Fi that isolates clients | Allow port 5173, or use a phone hotspot |
| Disk full, Docker fails | Old images and build cache | `docker builder prune`, `docker image prune` |
