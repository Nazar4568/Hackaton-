# Firmware

ESP-IDF 5.5.4 project for ESP32-S3-EYE: people detection (ESP-DL `pedestrian_detect`), camera, microphone, MQTT to the backend. Built outside Velxio and uploaded there as a `.bin` with File → Upload firmware. Details in [docs/CONTRACT.md](../docs/CONTRACT.md).

The token goes into `main/secrets.h` (copy from `main/secrets.h.example`). `secrets.h` is in `.gitignore`. A `.bin` built with a real token is a secret too.

## Current build

`release/firmware.bin` is the current merged image (SHA-256 in `release/SHA256SUMS.txt`). It captures 640x480 every 15 s, counts people with ESP-DL, measures noise and hum, and prints a `[RESULT]` line. It has no network code and no token. Upload it in Velxio with File → Upload firmware. Full description in [context/FIRMWARE.md](../context/FIRMWARE.md).
