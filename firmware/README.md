# Firmware

ESP-IDF 5.5.4 project for ESP32-S3-EYE: people detection (ESP-DL `pedestrian_detect`), camera, microphone, MQTT to the backend. Built outside Velxio and uploaded there as a `.bin` with File → Upload firmware. Details in [docs/CONTRACT.md](../docs/CONTRACT.md).

The token goes into `main/secrets.h` (copy from `main/secrets.h.example`). `secrets.h` is in `.gitignore`. A `.bin` built with a real token is a secret too.
