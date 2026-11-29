# Architecture

## Components

| Component | What it does | Tech |
|---|---|---|
| Device | Counts people with its own model, measures noise, takes a photo of the empty room on request | ESP32-S3-EYE in the Velxio simulator, ESP-IDF, ESP-DL `pedestrian_detect`. See [FIRMWARE.md](FIRMWARE.md) |
| Broker | Routes messages between devices and backend by topic, enforces who may publish and subscribe what | flespi cloud MQTT, one ACL token per role |
| mock-devices | Pretends to be room devices with the same messages as the board, values and photos changeable over HTTP | Python, paho-mqtt |
| Backend | Everything that needs a decision: room state, bookings, no-shows, score, room checks, notifications, assistant, REST API | Python 3.11, FastAPI, SQLAlchemy |
| ↳ MQTT client thread | Receives telemetry, status and check results, sends commands, reconnects by itself | paho-mqtt network thread |
| ↳ Lifecycle loop | Every 5 s moves bookings on (start, check-in, no-show, left early, end, overstay), starts room checks, resends unanswered checks, updates device screens | Background thread |
| ↳ Vision worker | Runs the room check models on one photo at a time from a queue | Background thread, YOLO26 m and l, YOLOE-26. See [ROOM_CHECK.md](ROOM_CHECK.md) |
| ↳ Assistant | Builds a context of live room data, asks the LLM, checks the answer | OpenAI-compatible chat API |
| Database | Rooms, live device values, telemetry history, bookings, room checks, baselines, notifications, score events | PostgreSQL 16. Overlapping bookings are refused by an exclusion constraint |
| Web app | Floor maps, booking, notifications, profile, staff view, assistant, mobile layout | React, TypeScript, Vite. Served by nginx, which forwards `/api` to the backend |
| LLM API | Answers the room finder | Groq (`openai/gpt-oss-120b`) by default, local Ollama as an option |

## Data flow

```mermaid
flowchart LR
  subgraph Room
    EYE["ESP32-S3-EYE<br/>camera, mic"]
  end
  subgraph Cloud
    BR[("flespi broker")]
    LLM["Groq LLM API"]
  end
  subgraph Laptop["Laptop, docker compose"]
    MOCK["mock-devices"]
    subgraph BE["backend"]
      MQ["MQTT client thread"]
      LC["Lifecycle loop, 5 s"]
      VW["Vision worker + queue"]
      API["REST API"]
      AS["Assistant"]
    end
    DB[("PostgreSQL")]
    WEB["web: nginx + React"]
  end
  PHONE["Browser or phone"]

  EYE -- "telemetry, status, check_result" --> BR
  BR -- "cmd: display, run_check" --> EYE
  MOCK <--> BR
  BR <--> MQ
  MQ -- "live values" --> DB
  MQ -- "photo" --> VW
  VW -- "result, notifications" --> DB
  LC <--> DB
  LC -- "run_check, display" --> MQ
  API <--> DB
  AS --> LLM
  API --> AS
  PHONE -- "http :5173" --> WEB
  WEB -- "/api, polled every 5 s" --> API
```

## Who decides what

The device senses, the backend decides. One firmware works for every room: the device does not know room types, bookings or users.

| Device | Backend |
|---|---|
| How many people are in the frame (ESP-DL on the board) | Room state: free, booked, in use, checking, offline. Busy level of open rooms |
| Noise level | Bookings, check-in, no-show, left early, overstay |
| Refuses to take a photo while it sees people (`occupied`) | When a room check runs, and what the photo shows |
| On `run_check`: a fresh frame, people detection on that frame, then the photo | Reliability score |
| Logs the text it gets with `display` (the LCD shows the camera preview) | Who gets which notification, what the screen text is |

## What is simulated, what is external

| Part | In the demo | In a real deployment |
|---|---|---|
| Board | ESP32-S3-EYE emulated in Velxio in the browser | A real board on the wall of each room |
| Camera | The laptop webcam, fed to the emulated camera by Velxio | The board camera |
| Rooms | 1 room with the board (`a-2-14`), 5 rooms from mock-devices with stored room photos | One device per room |
| Broker | flespi in the cloud | Own broker with TLS |
| LLM | Groq API | Any OpenAI-compatible API, or a local model |

For the backend a simulated room looks exactly like a real one.

## Privacy

- **Photos only of empty rooms.** The device decides this itself: on `run_check` it takes a fresh frame and runs its people detector on that same frame. If it sees anyone, it answers `occupied` and sends no image. This holds even if the backend asks by mistake.
- **Telemetry is numbers only:** people count and noise level.
- **Bookable rooms never show how many people are inside**, only whether someone is there (`occupied`, `in_use`). Open rooms show the count.
- **The photo after a booking is not stored.** It lives in memory until the models are done. What remains: crops of forgotten items in the booker's notification, and the annotated photo in the staff notification about mess.
- **Forgotten items go only to the booker**, never to other students.
- **Identity comes from the booking**, not from the camera. There is no face recognition.
- The clean baseline photo per room is stored, it is taken by staff of an empty room.

## Limitations and next steps

- One board in a simulator. The emulated camera gets 320x240 webcam frames, so small items are hard to see.
- flespi over plain TCP. Next: own Mosquitto with the same roles, TLS on real hardware.
- No login. Next: university SSO.
- Polling every 5 s. Next: push updates.
- Planned room checks: projector and lights left on. The fields for them (`hum`, `brightness`) are already sent but not used.
- Planned: score appeals, occupancy forecast.
