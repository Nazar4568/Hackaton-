# 06 · Room Check with photo

A run_check command wakes the camera task. The detector evaluates a fresh frame, and a valid zero-person result with valid audio allows a JPEG of that same frame. The event contains its brightness and a Base64 photo. An occupied or failed check sends an event without a photo.

Use the configured room cmd and event topics to exercise the path. Each request has a 29-second device budget. The firmware checks the complete photo message against its 64 KiB MQTT buffer.

## Build and run

From an activated ESP-IDF 5.5.4 PowerShell, run `.\build.ps1` in this folder. First configure downloads the pinned Espressif components and applies the included ESP-DL patch. A copy of the ESP32-S3 model and its license are in [models](models/).

Upload the resulting `build/firmware.bin` to the ESP32-S3-EYE in Velxio. It is a merged image for flash offset `0x0`.

For private MQTT testing, copy [the empty template](main/secrets.h.example) to `main/secrets.h`, supply local credentials and rebuild.
