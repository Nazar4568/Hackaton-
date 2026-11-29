# Documentation

Start with the root [README](../README.md) (problem, features, quick start). Then:

| Order | File | Read it for |
|---|---|---|
| 1 | [ARCHITECTURE.md](ARCHITECTURE.md) | Components, data flow, device vs backend, privacy |
| 2 | [USER_FLOW.md](USER_FLOW.md) | What students and staff do, booking states, timers, score, room states |
| 3 | [COMMUNICATION.md](COMMUNICATION.md) | Broker, topics, roles, connection life cycle, timings, sequence diagrams, workarounds |
| 4 | [CONTRACT.md](CONTRACT.md) | Exact MQTT messages |
| 5 | [API.md](API.md) | REST endpoints, fields, error codes |
| 6 | [ROOM_CHECK.md](ROOM_CHECK.md) | Room check after a booking |
| 7 | [MODELS.md](MODELS.md) | Every model and how it is used |
| 8 | [DECISIONS.md](DECISIONS.md) | Why things are the way they are |
| 9 | [OPERATIONS.md](OPERATIONS.md) | Configuration, tokens, demo preparation, logs, problems |
| - | [FIRMWARE.md](FIRMWARE.md), [firmware/README.md](../firmware/README.md) | The ESP32-S3-EYE firmware |
| - | [dev-notes/](dev-notes/) | Vision review, Velxio and broker tests |

Module READMEs only cover running a module on its own: [backend](../backend/README.md), [web](../web/README.md), [mock-devices](../mock-devices/README.md), [Velxio test sketches](../tools/velxio-tests/README.md).
