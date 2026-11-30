# Firmware

ESP-IDF 5.5.4 project for ESP32-S3-EYE: people detection (ESP-DL `pedestrian_detect`), camera, microphone, MQTT to the backend. Built in Velxio in ESP-IDF mode (an uploaded `.bin` gets no network). Details in [docs/CONTRACT.md](../docs/CONTRACT.md).

The token goes into `main/secrets.h` (copy from `main/secrets.h.example`). `secrets.h` is in `.gitignore`. A `.bin` built with a real token is a secret too.

## Current build

See the [six firmware milestones](esp32-s3-eye-milestones/README.md) for the standalone projects and merged images with empty credentials. To check camera capture, LCD preview and people detection without a broker, upload the milestone 02 BIN into an ESP32-S3-EYE project in Velxio and read the `[RESULT]` lines in Serial. See the [build results](esp32-s3-eye-milestones/BUILD-RESULTS.md) for checksums and verification status.
