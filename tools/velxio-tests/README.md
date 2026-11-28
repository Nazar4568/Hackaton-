# Velxio feasibility tests

## ESP32-S3-EYE (chosen board, 28 Nov 2026)

| Test | Result |
|---|---|
| PSRAM | 8 MB, works |
| TFLite Micro person detection 96x96 | Runs, 83 KB arena |
| Accuracy on a real photo (640x480, three pedestrians) | Person probability 0.96 |
| Inference time | 1.0-2.0 s per 96x96 run |
| JPEG decode 640x480 on the board | 1.7 s |
| Camera | VGA 640x480 RGB565 works, frames come from the webcam after the Camera button is on |
| Live webcam frames through the model | Works, about 1-1.5 s per run |
| Microphone (I2S, pins 41/42/2) | Works (test tone, or the computer mic with the Mic button) |
| Wi-Fi + MQTT to broker.hivemq.com | Works, CONNACK accepted |
| Run time on the free plan | Ran 4+ minutes without being stopped (exact limit unknown) |
| Emulated clock | About 0.83x real time |
| ESP-DL (pedestrian_detect) | **Not available.** Velxio blocks a custom idf_component.yml and does not ship ESP-DL headers |
| Build time | 3-5 min per build (queue + full build) |

Notes
- With fb_count 2 and CAMERA_GRAB_LATEST the camera driver prints `cam_hal: FB-OVF` when frames are read rarely. Use fb_count 1 and CAMERA_GRAB_WHEN_EMPTY in the real firmware.
- Without signing in, Velxio allows only 3 builds. Every team member needs a free account.

## XIAO ESP32S3 Sense (first tests)

| Test | Result |
|---|---|
| Wi-Fi Velxio-GUEST | OK |
| MQTT CONNECT to broker.hivemq.com, test.mosquitto.org, broker.emqx.io | OK, all accepted |
| HTTP to the internet | OK (200) |
| CPU speed | about 5-6x slower than a real ESP32-S3 (int8 MAC benchmark) |
| TFLite Micro person detection 96x96 | Runs, 1.3-1.9 s per frame |

## Files

- `eye_test.ino` - full ESP32-S3-EYE test (model, photo, camera, mic, Wi-Fi, MQTT)
- `tflm_person_test.ino` - minimal TFLite Micro test
- `net_test.ino` - Wi-Fi, MQTT and HTTP test

## How to make model.h and img.h

Download `person_detect.tflite` from the tflite-micro repo
(`tensorflow/lite/micro/models/person_detect.tflite`) and run

```
xxd -i person_detect.tflite > model.h
```

Rename the array to `g_model`, the length to `g_model_len`, and add `alignas(16)` in front of the array.
Do the same with any JPEG for `img.h` (`g_ped_jpg`, `g_ped_jpg_len`).
In Velxio create the files with the "New file" button and paste the content.
