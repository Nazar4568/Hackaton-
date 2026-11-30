# Firmware

ESP-IDF 5.5.4 firmware for the ESP32-S3-EYE. Sources in [firmware/](../firmware/). Messages it exchanges: [CONTRACT.md](CONTRACT.md), connection life cycle: [COMMUNICATION.md](COMMUNICATION.md#4-device-connection-life-cycle).

## Build

- Built **inside Velxio in ESP-IDF mode**. Firmware loaded with File → Upload firmware runs, but never reaches the network (DHCP and ARP work, the TCP SYN to the broker gets no answer).
- People detection is built with portable scalar kernels (`VELXIO_SCALAR=ON`), because the emulator crashes on the optimised S3 SIMD kernels. A real board uses the native kernels.
- The [six firmware milestones](../firmware/esp32-s3-eye-milestones/README.md) include Windows build instructions and merged images with empty credentials.

## Secrets

- The broker login, Wi-Fi and ids come from a local header. `connectivity.cpp` includes `eye_secrets.h`. `firmware/eye_secrets.h.txt` and `firmware/main/secrets.h.example` are templates with empty values.
- Put the `devices` token into your local copy only, never commit it. `firmware/main/secrets.h` and `firmware/eye_secrets.h` are in `.gitignore`.
- A firmware image built with a real token contains the token. Do not commit or share it.

## What the board does

| Part | Behaviour |
|---|---|
| Camera | 640x480 RGB565, one frame every 20 s |
| People count | ESP-DL `pedestrian_detect` (Pico S8 v1) on the frame, letterboxed to the model input. The number of boxes is `people` |
| Noise | Microphone over I2S on the second core: RMS once a second as relative dB, `hum` (share of energy in the 45-75 Hz band) from an FFT about every 5 s |
| Wi-Fi | `Velxio-GUEST`, open network, DHCP, DNS for the broker |
| MQTT | `esp-mqtt`, client id = device id, keepalive 30 s, QoS 0. Last will: retained `status` `offline` |
| `status` | Retained `online` with the firmware version after every connect, then it subscribes to its `cmd` topic |
| `telemetry` | Every 10 s: `people` from the latest frame, `noise`, `hum`. Skipped while the audio values are stale |
| `run_check` | Takes a fresh frame captured after the request and runs the detector on that same frame. People found: `occupied`, no photo. Nobody: JPEG 640x480 at quality 85 in `check_result`. Failure, or a detection it cannot trust: `error` with a `reason` |
| `display` | Received and printed to the serial log. The LCD shows the camera preview |

The device does not know room types, bookings or users. The backend decides everything, see [ARCHITECTURE.md](ARCHITECTURE.md#who-decides-what).

## Serial log

Every step prints one line with a tag, for example `[WIFI]`, `[MQTT]`, `[TELEMETRY] | state=sent | people=0 | noise=...`, `[CHECK]`, `[CMD] | payload=...`, `[CAMERA]`, `[LCD]`. Open the Serial Monitor in Velxio at 115200 baud.

## Measured

- People detector in Velxio (scalar kernels): the reference photo gave 3 people with the same boxes and scores as the CPU reference, outputs equal bit for bit. About 4.7 s per detection.
- `check_result` messages up to 64 KB from Velxio through flespi arrive complete. More in [dev-notes/VELXIO_AND_BROKER_TESTS.md](dev-notes/VELXIO_AND_BROKER_TESTS.md).
