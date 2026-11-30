# 03 · People telemetry

A separate MQTT task publishes a fresh people count every 10 seconds from the camera loop, which runs every 20 seconds. The JSON contains v, deviceId and people. Missing or stale detections are skipped.

Subscribe to the configured room telemetry topic to inspect the payload. This was the interim people-only schema. A backend that requires a numeric noise field will reject these messages.

## Build and run

From an activated ESP-IDF 5.5.4 PowerShell, run `.\build.ps1` in this folder. First configure downloads the pinned Espressif components and applies the included ESP-DL patch. A copy of the ESP32-S3 model and its license are in [models](models/).

Upload the resulting `build/firmware.bin` to the ESP32-S3-EYE in Velxio. It is a merged image for flash offset `0x0`.

For private MQTT testing, copy [the empty template](main/secrets.h.example) to `main/secrets.h`, supply local credentials and rebuild.
