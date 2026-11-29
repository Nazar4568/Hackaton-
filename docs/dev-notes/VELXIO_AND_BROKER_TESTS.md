# Velxio and broker tests

Notes from the feasibility and network tests (28-29 Nov). The decisions that came out of them are in [DECISIONS.md](../DECISIONS.md), the workarounds in [COMMUNICATION.md](../COMMUNICATION.md#9-how-we-connected-and-what-we-worked-around).

## Board choice (tools/velxio-tests)

Sketches in [tools/velxio-tests](../../tools/velxio-tests/), run in the Velxio simulator.

| Test | Result |
|---|---|
| Wi-Fi `Velxio-GUEST` (open) | Works |
| MQTT CONNECT to public brokers (HiveMQ, Mosquitto test, EMQX) | Accepted |
| HTTP to the internet | Works |
| TLS (MQTT on 8883, HTTPS) | Fails, mbedTLS error -30592 on every handshake |
| ESP32-S3-EYE PSRAM | 8 MB, works |
| Camera | VGA 640x480 RGB565 works. Frames come from the webcam as 320x240, upscaled |
| Microphone (I2S) | Works, test tone or the computer mic |
| TFLite Micro person detection 96x96 | Runs, about 1-2 s per frame |
| Emulated clock | About 0.83x real time, CPU about 5-6x slower than a real ESP32-S3 |

With `fb_count 2` and `CAMERA_GRAB_LATEST` the camera driver prints `cam_hal: FB-OVF` when frames are read rarely, so the firmware uses `fb_count 1` and `CAMERA_GRAB_WHEN_EMPTY`.

## ESP-DL people detector

`pedestrian_detect` (Pico S8 v1) with scalar kernels found 3 people on the reference photo with the same boxes and scores as the CPU reference. The input and all six output CRCs matched bit for bit. About 4.7 s per detection, about 6.5 MB PSRAM free.

## flespi broker (tools/broker-test)

`tools/broker-test/broker-test.mjs` connects with the three role tokens (read from its own `.env`, never printed) and checks every allowed and forbidden action by **delivery**, not by SUBACK codes.

| Check from Velxio and the test | Result |
|---|---|
| Login to `mqtt.flespi.io:1883` with the `devices` token | Works |
| `check_result` of 20, 40, 64 KB | Arrive complete in about 0.4, 0.7, 1 s, connection stays alive |
| Real 640x480 webcam frame (JPEG q70, 25 KB message) | Arrives complete |
| `cmd` published with the `devices` token | Dropped |
| `devices` subscribes to `event` | flespi answers "granted", but delivers nothing |
| Last will | `offline` published after the board disconnects |

## Firmware upload vs build in Velxio

Firmware loaded with File → Upload firmware ran (camera, detector, audio), but never reached the network. A PCAP of the simulated network showed DHCP and ARP, but the TCP SYN to the broker got no answer. The firmware built inside Velxio in ESP-IDF mode connects. See [FIRMWARE.md](../FIRMWARE.md).
