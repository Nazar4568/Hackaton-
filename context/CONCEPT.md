# Campus Room Assistant

## Problem

- Rooms are booked but nobody uses them (ghost bookings).
- Students walk around to find a place that is free, quiet or not crowded.
- People leave rooms with forgotten items, projector or lights still on.

## Idea

A web app with a campus map, floor by floor. Each room has an ESP32-S3-EYE with a camera and a microphone that counts people and measures noise. All processing runs on the device, only numbers and labels leave it, never images of people. The app uses this data for two room types.

## Room types

| | Bookable room | Open room (no booking) |
|---|---|---|
| Before | Free or booked, current noise if the room is empty | Live people count and noise |
| During | No-show and early leave detection | - |
| After | Room check (items, projector, lights) | - |

## Scope

### Base version

- Floor map with floor switching, both room types
- Accounts (user, staff), booking, "My bookings"
- People count and noise level
- No-show auto-release
- Room check for forgotten items and projector
- Notifications to the user and to staff
- 2 real ESP32 (one bookable, one open room) + 3 simulated rooms

### Extended version (priority order)

1. Chat assistant over live room data
2. Reliability score for users
3. Sound type recognition (silence, typing, talk, loud group)
4. Lights check
5. Forecast from history ("usually quiet after 16:00"), on generated data

### Future (not built)

Extra sensors where they beat camera or audio: reed switch for windows, light sensor, CO2 sensor.

## User flows

### Find and book

1. User switches floors on the map. Rooms show their state, open rooms also show people and noise.
2. User opens a bookable room. If it is empty right now, the app shows the current noise level.
3. User books a slot, it appears in "My bookings".

### Booking lifecycle

| Case | Detection | Action | Reliability |
|---|---|---|---|
| On time | People present, room empty at slot end | Room check | - |
| No-show | No people 15 min after start | Booking released | Negative |
| Early leave | Room empty longer than 10 min | Rest of slot released, room check | Small negative |
| Short break | People back within 10 min | Nothing | - |
| Overstay | People inside after slot end, next booking started | Reminder to both users | Small negative |

Reliability is private and soft. First a reminder, then a lower limit of parallel bookings for repeated no-shows. Every negative event can be appealed. Time limits are configurable.

### Room check

Starts when the slot ends or users leave early, and the room has had zero people for 60 s.

| Check | Video | Audio | Notified |
|---|---|---|---|
| Forgotten item (laptop, phone, backpack, bag, umbrella, book) | Object detection vs empty-room baseline | - | Booker, later staff / lost and found |
| Room left untidy, compared with a clean baseline photo (see MESS_CHECK.md) | YOLO26 plus YOLOE-26, only objects new against the baseline | - | Booker (soft, no rating change) and cleaning staff |
| Projector on | Bright screen area | Fan hum | Facility staff |
| Lights on | Frame brightness vs lights-off baseline | - | Facility staff |

Forgotten items go only to the booker, never to everyone.

### Open rooms

User picks a room by people count and noise (extended: sound type and forecast).

### Chat assistant (extended)

User asks things like "where can four of us talk right now?". An LLM answers using tools that call our backend API (rooms, status, forecast, booking). It answers only from this data.

## Privacy

- Frames with people never leave the device.
- A check photo is taken only when the device sees nobody. The booker gets only crops of their own items, never the whole room. The photo is deleted after the check.
- Identity comes from the booking, not from face recognition.

## Architecture

```mermaid
flowchart LR
  D1[ESP32-S3-EYE bookable room] <--> B[(flespi MQTT broker)]
  D2[ESP32-S3-EYE open room] <--> B
  SIM[mock-devices] <--> B
  B <--> API[Backend API]
  API <--> DB[(PostgreSQL)]
  API --> V[Vision worker thread]
  WEB[Web app] <--> API
  WEB <--> LLM[Chat assistant]
  LLM -- tools --> API
```

The check photo goes through the broker inside `check_result`, there is no separate HTTP upload.

### Components

| Component | Responsibility | Tech |
|---|---|---|
| Device | People count on the device, noise and hum, telemetry, room check photo on command | ESP32-S3-EYE in Velxio, ESP-IDF 5.5.4, ESP-DL `pedestrian_detect` |
| Broker | Message bus between devices and backend | flespi (cloud MQTT, ACL tokens), local Mosquitto for offline runs |
| Simulator | Virtual rooms that publish the same messages as real devices | Python script (mock-devices) |
| Backend | Bookings, lifecycle rules, reliability, notifications, history, room check models | Python, FastAPI |
| Vision | Forgotten items and mess against a clean baseline, one worker thread | YOLO26 m and l, YOLOE-26 (see MESS_CHECK.md) |
| Database | Rooms, bookings, telemetry, baselines, notifications | PostgreSQL |
| Web app | Floor map (SVG per floor), booking, staff view, chat | React |
| Assistant | LLM with tool calls to the backend | Any LLM API with tool calling |

The device only reports and runs checks on command. All booking logic lives in the backend.

### Models

Models and methods are described in [MODELS.md](MODELS.md) and [MESS_CHECK.md](MESS_CHECK.md).

### MQTT

Topics, payloads and access rules are in [CONTRACT.md](CONTRACT.md). In short:

```
aau-hack-ping_india/rooms/{roomId}/telemetry   device -> backend, every 10-15 s
aau-hack-ping_india/rooms/{roomId}/status      online / offline (retained, last will)
aau-hack-ping_india/rooms/{roomId}/cmd         backend -> device (run_check, display)
aau-hack-ping_india/rooms/{roomId}/event       device -> backend (check_result with photo)
```

### Bookable room states

```mermaid
stateDiagram-v2
  [*] --> Free
  Free --> Booked: slot starts
  Booked --> Released: no people 15 min
  Booked --> InUse: people detected
  InUse --> Away: room empty
  Away --> InUse: back within 10 min
  Away --> Check: empty over 10 min
  InUse --> Check: slot ended, room empty
  InUse --> Overstay: slot ended, next booking started
  Overstay --> Check: room empty
  Check --> Free: notifications sent
  Released --> Free
```

## How it runs

### Hackathon setup

- Backend, database and web app run on one laptop (Docker Compose). The broker is flespi in the cloud.
- 2 ESP32-S3-EYE boards run in the Velxio simulator and connect to flespi.
- mock-devices publish 3 more rooms to the same broker. For the backend a simulated room looks exactly like a real one.

### University server

- One central broker cluster, TLS, credentials per device.
- A new room = a new device linked to the room by QR code, no code changes.
- Over-the-air firmware updates.
- University SSO instead of own accounts.
- Adapter to the existing university booking system.
- Only aggregated telemetry is stored, check photos are deleted automatically (GDPR).
- Offline devices are detected through the status topic.
