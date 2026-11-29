# Communication

How the parts talk to each other: device ↔ broker ↔ backend over MQTT, web app ↔ backend over REST, backend ↔ LLM over HTTPS. The exact message formats are in [CONTRACT.md](CONTRACT.md), the endpoints in [API.md](API.md).

```mermaid
flowchart LR
  EYE["Device"] -- "MQTT 1883" --> BR[("flespi")]
  MOCK["mock-devices"] -- "MQTT 1883" --> BR
  BE["Backend"] -- "MQTT 1883" --> BR
  WEB["Web app (browser, phone)"] -- "HTTP :5173, /api via nginx" --> BE
  BE -- "HTTPS" --> LLM["Groq LLM API"]
```

Arrows point from the side that opens the connection. Nobody connects to the device or to the laptop from outside.

## 1. Why a broker

The board runs in Velxio, which only reaches the internet. The backend runs on a laptop behind NAT. Neither can open a connection to the other. Both can open a connection out to a broker on the internet, and the broker routes messages by topic. This also gives us for free:

- **Last will:** the broker tells the backend when a device disappears.
- **Retained status:** a backend that starts later still learns which devices are online.
- **Access rules per client:** a device cannot send commands or read photos.

## 2. Broker: flespi

| Item | Value |
|---|---|
| Host, port | `mqtt.flespi.io`, `1883` |
| Protocol | MQTT 3.1.1 over plain TCP. TLS fails inside Velxio (see section 9), so it is off for everyone |
| Login | Username = a flespi token, password empty. Every flespi account is its own isolated namespace |
| Tokens | One ACL token per role. A token has an expiry date set when it is created, after that the role can not connect until a new token is put into `.env` or `secrets.h` |
| Free plan | 50 MQTT sessions, 100 MiB retained storage. We need about 8 |

### Roles and access

`P` = publish, `S` = subscribe. All topics are under `aau-hack-ping_india/rooms/+/`.

| Role | Used by | `telemetry` | `status` | `event` | `cmd` |
|---|---|---|---|---|---|
| `devices` | Board firmware | P | P | P | S |
| `mock` | mock-devices | P | P | P | S |
| `backend` | Backend | S | S | S | P |

`devices` and `mock` have the same rights but separate tokens, so either can be revoked alone. If a `devices` token leaks, the attacker can send fake telemetry and read commands, but cannot read `event` (no photos) and cannot send commands. Any MQTT broker with per-user ACLs (for example Mosquitto) can replace flespi with the same three roles: only `MQTT_HOST`, usernames and passwords change.

## 3. Topics

Prefix `aau-hack-ping_india/` is the team name without `$`, because `$` at the start of a topic is reserved for broker system topics.

| Topic | From → to | QoS | Retained | When |
|---|---|---|---|---|
| `rooms/{roomId}/telemetry` | device → backend | 0 | no | Periodically, see timings |
| `rooms/{roomId}/status` | device → backend | 0 | **yes** | `online` on connect, `offline` as last will |
| `rooms/{roomId}/cmd` | backend → device | 0 | no | `display` on screen changes, `run_check` for a room check |
| `rooms/{roomId}/event` | device → backend | 0 | no | `check_result`, the answer to `run_check` |

The device subscribes only to its own `cmd`. The backend subscribes with wildcards: `aau-hack-ping_india/rooms/+/telemetry`, `.../+/status`, `.../+/event`. The room is taken from the topic, so a new room needs no backend change, only an entry in `shared/rooms.json`.

QoS 0 everywhere: telemetry comes again in a few seconds, and `run_check` has its own resend with a timeout (section 6).

## 4. Device connection life cycle

```mermaid
stateDiagram-v2
  [*] --> WiFi: boot
  WiFi --> DHCP: join Velxio-GUEST (open)
  DHCP --> DNS: IP address
  DNS --> Connect: resolve mqtt.flespi.io
  Connect --> Online: CONNACK accepted
  Online --> Online: telemetry, cmd, check_result, PINGREQ
  Online --> Lost: no traffic for 1.5 x keepalive
  Lost --> [*]: broker publishes the last will
```

1. The board joins the Velxio Wi-Fi `Velxio-GUEST` (no password), gets an address by DHCP and resolves the broker by DNS.
2. MQTT `CONNECT` with client id = `deviceId`, the `devices` token as username, and a **last will**: retained `status` `offline` on its own room topic.
3. After `CONNACK` the device publishes retained `status` `online` and subscribes to its `cmd` topic.
4. It sends telemetry periodically. Keepalive pings keep the session open between messages.
5. If the device stops (simulator closed, network gone), the broker publishes the last will after 1.5 × keepalive without traffic. The board uses keepalive 30 s, so about 45 s.

A second connection with the same client id kicks out the first one, so every device id is unique.

## 5. Backend side

- **paho-mqtt in its own network thread** (`loop_start`). Handlers only do short database writes and put photos into the vision queue, so a slow model never blocks incoming messages.
- **Subscriptions with `+`** for `telemetry`, `status` and `event`, renewed in `on_connect`, so they survive a reconnect.
- **Reconnect** by itself with a delay from 1 to 30 s. Keepalive 60 s, client id `backend`.
- **Validation:** JSON object with `"v": 1`, a known room, `people` an integer and `noise` a number. Anything else is logged and dropped.
- **Telemetry:** live values per room are overwritten, one history sample per room is stored at most every 60 s. `empty_since` is set when `people` becomes 0.
- **Status:** `online` also makes the next lifecycle tick send the screen text again.
- **Offline:** a room is `offline` if its last status is `offline` or nothing arrived for 30 s (`ONLINE_TIMEOUT_S`). Whichever comes first.
- **Commands** are sent from the lifecycle loop: `display` and `run_check`.

## 6. Timings

| What | Value | Where it is set |
|---|---|---|
| `status` `online` | Once on every connect, retained | Device |
| `telemetry` from the board | Every 10 s, `people` from the latest frame (one frame every 20 s) | Firmware, see [FIRMWARE.md](FIRMWARE.md) |
| `telemetry` from mock-devices | Every 10 s, and at once after a value is changed over HTTP | `MOCK_TELEMETRY_S` |
| Lifecycle loop | Every 5 s | `LIFECYCLE_TICK_S` |
| `display` | When the screen text of a room changes, and again after the device comes online. Only for bookable rooms | Backend |
| Room offline | Nothing for 30 s, or `status` `offline` | `ONLINE_TIMEOUT_S` |
| `run_check` start | Booking ended, room empty for 60 s (10 s in demo mode) | `EMPTY_AFTER_S` |
| `run_check` resend | No `check_result` within 30 s: sent again, 3 tries in total, then the check is an `error` | `CHECK_TIMEOUT_S`, `CHECK_MAX_ATTEMPTS` |
| `check_result` | Device answers within 30 s | Device |
| Room check models | About 1-3 s per photo on a laptop CPU | Vision worker |
| Web app polling | Every 5 s | Web app |
| Assistant | Times out after 15 s | `ASSISTANT_TIMEOUT_S` |

## 7. Sequences

### 7.1 Device connects, first screen

```mermaid
sequenceDiagram
  participant D as Device
  participant B as flespi
  participant BE as Backend
  D->>B: CONNECT (devices token, last will: status offline, retained)
  B-->>D: CONNACK
  D->>B: status {"state":"online"} (retained)
  D->>B: SUBSCRIBE rooms/a-2-14/cmd
  B->>BE: status online
  Note over BE: room online, screen text marked as not sent
  BE->>B: cmd display ["A 2.14","FREE"]
  B->>D: cmd display
  Note over D: prints the lines to the serial log
```

### 7.2 Telemetry to the map

```mermaid
sequenceDiagram
  participant D as Device
  participant B as flespi
  participant BE as Backend
  participant DB as Postgres
  participant W as Web app
  D->>B: telemetry {"people":2,"noise":48.5}
  B->>BE: telemetry
  BE->>DB: live values, empty_since, history sample (max 1 per min)
  loop every 5 s
    BE->>DB: lifecycle: check-in, no-show, end of booking
    BE->>B: cmd display (only if the text changed)
  end
  W->>BE: GET /api/rooms/state (every 5 s)
  BE-->>W: a-2-14 in_use, occupied true
```

### 7.3 End of a booking: room check

```mermaid
sequenceDiagram
  participant D as Device
  participant B as flespi
  participant BE as Backend
  participant VW as Vision worker
  participant W as Web app
  Note over BE: booking ended, checkStatus pending
  D->>B: telemetry people 0 (for 60 s)
  B->>BE: telemetry
  BE->>B: cmd run_check {"requestId":"che-1a2b"}
  B->>D: run_check
  Note over D: fresh frame, people detection on it: 0
  D->>B: event check_result status ok + JPEG 640x480 (base64)
  B->>BE: check_result
  BE->>VW: photo into the queue
  VW->>VW: compare with the clean baseline
  VW-->>BE: items, mess, messScore
  BE->>BE: item_left to the booker (crop), mess to staff (annotated photo)
  W->>BE: GET /api/notifications
  BE-->>W: "Looks like a laptop was left in A 2.14."
```

If there is no answer in 30 s, `run_check` is sent again with the same `requestId`, at most 3 times in total.

### 7.4 Someone is in the room (privacy)

```mermaid
sequenceDiagram
  participant D as Device
  participant B as flespi
  participant BE as Backend
  BE->>B: cmd run_check
  B->>D: run_check
  Note over D: fresh frame, detector sees 1 person
  D->>B: check_result status occupied (no photo)
  B->>BE: check_result occupied
  Note over BE: check stays pending, tried again after the room is empty for 60 s
  Note over BE: for a baseline request: baseline_failed to staff
```

### 7.5 Device disappears

```mermaid
sequenceDiagram
  participant D as Device
  participant B as flespi
  participant BE as Backend
  participant W as Web app
  D-xB: connection lost (simulator closed)
  Note over B: no traffic for 1.5 x keepalive
  B->>BE: status {"state":"offline"} (last will, retained)
  Note over BE: room offline, no-shows paused, no screen updates
  W->>BE: GET /api/rooms/state
  BE-->>W: a-2-14 offline (grey, dashed)
```

Even without the last will, the backend shows the room offline after 30 s without messages.

## 8. Web app ↔ backend, backend ↔ LLM

**Web app ↔ backend.** Plain REST with JSON ([API.md](API.md)).

- The web app polls room state, my bookings and notifications every 5 s in one shared loop.
- nginx in the web container serves the app and forwards `/api` to the backend inside the Docker network. The browser talks only to its own origin, so a phone in the same network needs only `http://<laptop IP>:5173`.
- No login in the demo: the selected user is sent as the `X-User-Id` header.

**Backend ↔ LLM.** One client for any OpenAI-compatible chat API (`POST {LLM_BASE_URL}/chat/completions`), Groq by default.

- The context per question: current time in Europe/Vienna, every room with type, capacity, status, `freeUntil`, free time today as ranges, busy level and people count for open rooms, noise as a word, an offline flag. Never the people count of bookable rooms.
- The reply is asked as a JSON object (`response_format`). Providers without it are parsed from the text the same way.
- The backend drops unknown room ids, keeps at most 3, and takes name, status and `freeUntil` from its own data. Invalid JSON is tried once more. Rate limits (429), timeouts and unreachable providers give `503 assistant_unavailable`.
- Some providers sit behind Cloudflare, which refuses the default Python user agent, so the client sends its own.

## 9. How we connected and what we worked around

| Problem | How we found it | What we did |
|---|---|---|
| **TLS does not work in Velxio.** Every TLS handshake on the emulated ESP32-S3-EYE fails with mbedTLS error -30592, plain HTTPS too | Test sketches in `tools/velxio-tests` | Plain TCP on port 1883. Real boards can use TLS on 8883 |
| **flespi says "granted" to a forbidden subscribe**, then delivers nothing | `tools/broker-test`: the `devices` token subscribes to `event`, we publish an event, nothing arrives | We never trust SUBACK codes. The broker test checks delivery: every forbidden publish and subscribe must deliver nothing |
| **Photo size.** A 640x480 JPEG needs one big message | Messages of 20, 40 and 64 KB sent from Velxio, all arrived complete in 0.4-1 s, connection stayed alive | One `check_result` up to 64 KB, no splitting. The MQTT buffer on the device must hold 64 KB |
| **Firmware from File → Upload firmware never reaches the network** | PCAP of the simulated network: DHCP and ARP are there, TCP SYN to the broker gets no answer | The firmware is built inside Velxio in ESP-IDF mode, that build reaches the broker. See [FIRMWARE.md](FIRMWARE.md) |
| **Groq rejects the default Python user agent** (Cloudflare 403, error 1010) | Assistant calls failed | The backend sends its own `User-Agent` |
| **Webcam frames in Velxio are 320x240**, upscaled to 640x480 | Checked in the page | Big items for the live demo. mock-devices send real 640x480 room photos |

Notes from these tests are in [dev-notes/](dev-notes/).
