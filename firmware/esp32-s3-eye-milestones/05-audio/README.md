# 05 · Audio and full telemetry

A separate FreeRTOS task reads the microphone over I2S at 16 kHz. It computes RMS-based noise about once per second and uses a 2048-sample Hann-windowed FFT to estimate hum in the 45–75 Hz band about every five seconds.

MQTT publishes people, noise and hum from fresh valid measurements every 10 seconds. The noise value is relative to the microphone signal level. Inspect Serial for invalid audio or skipped telemetry.

## Build and run

From an activated ESP-IDF 5.5.4 PowerShell, run `.\build.ps1` in this folder. First configure downloads the pinned Espressif components and applies the included ESP-DL patch. A copy of the ESP32-S3 model and its license are in [models](models/).

Upload the resulting `build/firmware.bin` to the ESP32-S3-EYE in Velxio. It is a merged image for flash offset `0x0`.

For private MQTT testing, copy [the empty template](main/secrets.h.example) to `main/secrets.h`, supply local credentials and rebuild.
