# 04 · Room Check

Publish a JSON run_check command with v=1 and a unique requestId on the configured room cmd topic. The camera task wakes and runs the detector on a fresh frame. Replies use the event topic and carry the original requestId.

A positive people count yields occupied. A successful zero-person result yields photo_unavailable in this milestone. Periodic people telemetry continues alongside Room Check.

## Build and run

From an activated ESP-IDF 5.5.4 PowerShell, run `.\build.ps1` in this folder. First configure downloads the pinned Espressif components and applies the included ESP-DL patch. A copy of the ESP32-S3 model and its license are in [models](models/).

Upload the resulting `build/firmware.bin` to the ESP32-S3-EYE in Velxio. It is a merged image for flash offset `0x0`.

For private MQTT testing, copy [the empty template](main/secrets.h.example) to `main/secrets.h`, supply local credentials and rebuild.
