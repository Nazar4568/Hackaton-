# 02 · Camera, detector and MQTT

The camera captures a VGA RGB565 frame every 20 seconds. The LCD previews the full frame and ESPDet-Pico S8 v1 runs once on a 224 × 224 letterboxed input. The people count appears in Serial.

The MQTT client starts after DHCP and publishes online/offline status. Incoming commands are logged. This milestone uses the camera and detector locally.

## Build and run

From an activated ESP-IDF 5.5.4 PowerShell, run `.\build.ps1` in this folder. First configure downloads the pinned Espressif components and applies the included ESP-DL patch. A copy of the ESP32-S3 model and its license are in [models](models/).

Upload the resulting `build/firmware.bin` to the ESP32-S3-EYE in Velxio. It is a merged image for flash offset `0x0`.

For private MQTT testing, copy [the empty template](main/secrets.h.example) to `main/secrets.h`, supply local credentials and rebuild.
