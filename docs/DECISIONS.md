# Decisions

Key decisions, each as: decision / context / options / why / consequences.

## 1. MQTT through a broker, not HTTP from the device

- **Context.** The board runs in Velxio and only reaches the internet. The backend runs on a laptop behind NAT.
- **Options.** Device calls the backend over HTTP; backend polls the device; both talk through an MQTT broker.
- **Why.** Neither side can reach the other, both can reach a broker. MQTT also gives last will (offline detection), retained status and per-client access rules.
- **Consequences.** One more external service. Commands to the device are fire-and-forget, so `run_check` needs its own timeout and resend.

## 2. flespi now, own Mosquitto as the next step

- **Context.** We needed a working broker with ACL in the first hours.
- **Options.** Public test brokers (no access control); flespi (cloud, ACL tokens); own Mosquitto on a cloud VM.
- **Why.** flespi gave isolated namespaces and ACL tokens in minutes, no server to run.
- **Consequences.** Depends on a cloud account. Topics and roles are broker-neutral, so moving to Mosquitto changes only host and logins (Planned).

## 3. Plain TCP without TLS in the simulator

- **Context.** Every TLS handshake on the emulated ESP32-S3-EYE fails with mbedTLS error -30592.
- **Options.** TLS (does not work in Velxio); plain TCP with tight ACL.
- **Why.** It is the only thing that works in the emulator.
- **Consequences.** Tokens and payloads travel unencrypted. ACL limits the damage. Real boards should use TLS on port 8883.

## 4. Build the firmware in Velxio in ESP-IDF mode

- **Context.** Firmware loaded with File → Upload firmware never reached the network: in a PCAP, DHCP and ARP worked, TCP SYN got no answer.
- **Options.** Keep uploading external `.bin` files; build inside Velxio in ESP-IDF mode.
- **Why.** The ESP-IDF build inside Velxio connects to the broker.
- **Consequences.** Builds depend on Velxio. Details in [FIRMWARE.md](FIRMWARE.md).

## 5. People detection on the device

- **Context.** Bookings need check-in and no-show, open rooms need a people count. Frames with people are sensitive.
- **Options.** Stream frames to the backend and detect there; detect on the board and send the count.
- **Why.** Only a number leaves the device. Less traffic, no images of people anywhere.
- **Consequences.** A small model (ESP-DL `pedestrian_detect`) with a fixed threshold. In Velxio it runs on scalar kernels and is slow (seconds per frame), so telemetry is not faster than one detection.

## 6. Privacy rule on the device

- **Context.** The room check needs a photo, but never with people in it.
- **Options.** The backend decides from recent telemetry; the device decides at the moment of the photo.
- **Why.** Telemetry can be seconds old. On `run_check` the device takes a fresh frame and runs the detector on that same frame. People found: `occupied`, no photo. This holds even if the backend asks by mistake.
- **Consequences.** A check can be delayed until the room is empty. The backend retries after `occupied`.

## 7. One 640x480 JPEG per message, up to 64 KB

- **Context.** The room check needs a photo that the backend models can read.
- **Options.** Bigger frames split into parts; one message per photo.
- **Why.** The backend models work at 640 px, a bigger frame does not help them. 20-64 KB messages through flespi were tested from Velxio and arrived complete.
- **Consequences.** No reassembly code. The device MQTT buffer must hold 64 KB.

## 8. The backend decides, the device only senses

- **Context.** Rooms differ (bookable, open), rules change often.
- **Options.** Logic in the firmware; logic in the backend.
- **Why.** One firmware for every room. Rule changes need no firmware rebuild. The device does not know room types, bookings or users.
- **Consequences.** The screen text also comes from the backend (`display`), the device does not interpret it.

## 9. Room check against a clean baseline, no vision LLM

- **Context.** "Is something left behind or messy" depends on what the room normally looks like.
- **Options.** Ask a vision LLM about the photo; detect objects and compare with a clean photo of the same room.
- **Why.** Comparison with a baseline taken by staff ignores furniture and things that belong there. Runs locally, no photo leaves the laptop, results are repeatable.
- **Consequences.** Staff must set a baseline per room, with the same camera position and light. Without it the check is skipped (`baseline_missing`).

## 10. YOLO26 + YOLOE ensemble, one worker thread with a queue

- **Context.** Common items (laptop, phone, bottle) are COCO classes, others (keys, wallet, wrappers) are not. The models are not thread-safe.
- **Options.** One model; several models in parallel threads; several models in one worker.
- **Why.** YOLO26 m and l give stable COCO classes, YOLOE-26 with text prompts adds the rest. One thread owns all models and takes photos from a queue.
- **Consequences.** Checks run one after another, about 1-3 s each on CPU. MQTT handlers never wait for the models.

## 11. Postgres exclusion constraint against overlapping bookings

- **Context.** Two people may book the same slot at the same moment.
- **Options.** Check in the application; let the database refuse.
- **Why.** `EXCLUDE USING gist (room_id WITH =, tstzrange(start, end) WITH &&)` makes overlaps impossible, even under races.
- **Consequences.** The API turns the violation into `409 slot_taken`.

## 12. 30-minute slot grid

- **Context.** Free-form times make the calendar and the no-show window hard to read.
- **Options.** Any start and end; a fixed grid.
- **Why.** Simple calendar, simple rules: start and end on :00 or :30, up to 4 hours, up to 14 days ahead.
- **Consequences.** A booking made in the middle of a slot is shorter than its slot. Its no-show window is counted from creation.

## 13. No-show without a photo, penalty only with a full window and an online device

- **Context.** A no-show must not punish someone the system could not see.
- **Options.** Always penalise; penalise only when we are sure.
- **Why.** The device count is enough to see that nobody came, no photo is needed. Points are taken only if the device was online and the person had the whole 15 minutes to arrive.
- **Consequences.** No room check after a no-show (nobody was there). Bookings shorter than the window end without points.

## 14. Reliability score

- **Context.** Ghost bookings block rooms for others.
- **Options.** Bans; public ratings; a private, soft score.
- **Why.** A private score 0-100: on time +2, left early -5, overstay -5, no-show -15. Room check results never change it.
- **Consequences.** Only the user sees their score. Appeals and a lower booking limit for low scores are Planned.

## 15. Polling every 5 s instead of WebSocket

- **Context.** The map should feel live.
- **Options.** WebSocket or SSE push; polling.
- **Why.** Telemetry itself comes every few seconds. Polling is simple, survives reconnects and works through nginx without extra setup.
- **Consequences.** Up to 5 s delay in the UI. Push is a next step.

## 16. Assistant through an OpenAI-compatible API (Groq), not a local model by default

- **Context.** We tried `qwen2.5:3b` in Ollama on CPU: 6-60 s per answer, it ignored times and group sizes, and the image needs about 10 GB of disk.
- **Options.** Local small model; local model plus a rule-based filter in the backend; a strong hosted model.
- **Why.** Groq `openai/gpt-oss-120b` answered all test questions correctly in 1-2 s. One client works with any OpenAI-compatible API, so Ollama stays an option (`--profile local-llm`).
- **Consequences.** Needs an API key and internet. No filter in the backend: the model reads the request itself. The backend only drops unknown room ids, keeps at most 3, and takes name, status and free time from its own data.

## 17. Demo mode timers

- **Context.** Real timers (15 min no-show, 10 min away) do not fit into a pitch.
- **Options.** Change config before the demo; one switch.
- **Why.** `DEMO_MODE=true` shortens the timers (see [USER_FLOW.md](USER_FLOW.md#timers)) and enables Reset demo. An explicitly set timer always wins.
- **Consequences.** Same code paths in demo and normal mode.

## 18. Model weights in a Docker volume

- **Context.** Weights are about 400 MB, the image is rebuilt often.
- **Options.** Bake into the image; download into a volume.
- **Why.** Code rebuilds stay fast, weights are downloaded once. The backend runs from the weights folder, so extra downloads (the YOLOE text encoder) land there too.
- **Consequences.** The first start needs internet.

## 19. nginx forwards /api

- **Context.** The app was built with `http://localhost:8000` as API address, which a phone cannot reach.
- **Options.** Build with the laptop IP; a proxy.
- **Why.** The app calls `/api` on its own origin, nginx forwards it. One port, works from any device.
- **Consequences.** `VITE_API_URL` stays empty by default.

## 20. X-User-Id and a user switcher instead of login

- **Context.** A demo needs to switch between student and staff in seconds.
- **Options.** Real accounts; a header with the user id.
- **Why.** Fast demo, no passwords to manage.
- **Consequences.** Anyone can act as anyone. Real use needs university SSO.

## 21. Projector hum and lights postponed

- **Context.** The concept also checked projector and lights after a booking.
- **Options.** Build them now; focus on items and mess.
- **Why.** Items and mess are the core story and needed the time. The device already sends `hum` and `brightness`.
- **Consequences.** Planned. The backend stores `hum` but does not use it, `brightness` is ignored.

## 22. No keys in the repo or the firmware

- **Context.** The repo is public, the firmware image contains whatever token it was built with.
- **Options.** Shared team tokens in code; secrets only in local files.
- **Why.** Tokens live only in `.env` and the local firmware secrets header (see FIRMWARE.md), both in `.gitignore`. Each role has its own token with ACL rules on the broker.
- **Consequences.** Everyone creates their own tokens. A firmware image built with a real token is a secret too.
