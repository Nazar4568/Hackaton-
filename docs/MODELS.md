# Model proposals

The device is an ESP32-S3 with a camera and a microphone. It has no NPU, so we use ready models where they exist, simple image and signal processing where that is enough, and train only one model ourselves.

## Required (base version)

| Task | Proposal | Trained by us |
|---|---|---|
| People count | ESP-DL pedestrian detection on the device (tested in Velxio) | No, ready model |
| Forgotten items and mess | YOLO26 m and l (COCO) plus YOLOE-26 with text prompts on the backend, compared with a clean baseline photo (see MESS_CHECK.md) | No, ready models |
| Projector | Bright rectangle in frame + fan-hum band energy | No, no ML |
| Noise level | RMS level | No, no ML |

## Optional (extended version, priority order)

| Task | Proposal | Trained by us |
|---|---|---|
| Chat assistant | Cloud LLM with tool calls | No |
| Sound type | Edge Impulse audio classifier | Yes |
| Lights | Frame brightness vs baseline | No, no ML |
| Forecast | Statistics on the backend | No, no ML |

## Why we train so little

Training needs recorded data, labelling and tuning, and every trained model is a risk that it won't work on the day of the demo. Where a ready model or simple processing solves the task, we use it. We train only where nothing ready exists. The only trained model (sound type) is optional, so the base version works even if training fails.

## People count

- **Model.** ESP-DL `pedestrian_detect`, model Pico S8 v1, input 224x224. Count the boxes.
- **Tested in Velxio.** Scalar build, 3 people found on the reference photo, outputs equal to the CPU reference bit for bit, about 4.7 s per frame. A count every 10 s is enough for room state. A real board uses the hardware accelerated build.
- **Still to test.** The model is meant for standing or walking people. Check that it counts people sitting at a table, with the webcam in Velxio.

## Forgotten items

- **Proposal.** YOLO26m (COCO) on the backend, on the photo from `run_check`. Photos come only a few times per hour, so CPU is enough (about 0.2 s per photo).
- **Classes we use.** Laptop, cell phone, backpack, handbag, umbrella, book, bottle, cup.
- **Output.** A box per item. The backend cuts out the item and sends only this crop to the booker.
- **Not in COCO.** Chargers, keys, earbuds, wallets and student cards come from YOLOE-26 with text prompts. Anything both miss still shows up as an unexplained change on the desk for staff.

## Untidy room

See MESS_CHECK.md. Same pipeline as forgotten items, with YOLOE-26 text prompts for cups, papers and wrappers. Only objects that are new against the clean baseline count. Soft notification to the booker without rating change, cleaning notification to staff.

## Projector

- **Video.** Find a large bright rectangle in the frame (threshold plus contour). Plain image processing.
- **Audio.** Energy in the frequency band of the projector fan hum compared to a quiet-room baseline (FFT). Plain signal processing.
- **Decision.** Projector is "on" when both agree. This is our main example of confirming with two signals.
- **Later.** The sound type classifier can take over the audio part.

## Noise level

- **Proposal.** RMS of the mic signal converted to a relative dB value, averaged over a few seconds.
- **Note.** Without calibration this is relative, not exact dB. That is enough to compare rooms.

## Lights

- **Proposal.** Mean brightness of the frame compared to a lights-off baseline taken at setup.
- **Note.** Daylight changes the result. Compare with the time of day or only check after dark in the demo.

## Sound type

- **Proposal.** Small audio classifier built in Edge Impulse (MFCC features and a small neural network), exported as a C++ library for ESP-IDF.
- **Classes.** Silence, typing and paper, quiet talk, loud group, projector fan.
- **Data.** We record samples ourselves, a few minutes per class, in real rooms.
- **Alternative.** Rules on noise level and its variation over time. Weaker, but needs no training.

## Forecast

- **Proposal.** Average people count and noise per room, weekday and hour, computed on the backend. No ML needed.
- **Data.** Generated history for the demo, clearly labelled as simulated.

## Chat assistant

- **Proposal.** Cloud LLM with tool calling. Tools call our backend API (list rooms, room status, forecast, create booking).
- **Rule.** The assistant answers only from tool results and never invents rooms.

## Hardware requirement

ESP32-S3 with 8 MB PSRAM and 8 MB flash (ESP32-S3-EYE). The people detector leaves about 6.5 MB PSRAM free. Item and mess checks run on the backend, so the device needs nothing more.

## Test first

1. Pedestrian model on seated people.
2. YOLO26m on our objects (laptop, phone, bottle) with Velxio frames (320x240 upscaled) and with real 640x480 photos.
3. Mess check on test pairs: clean vs clean, clean vs untidy, clean vs moved chair.
4. Projector fan hum visible in the spectrum from our mic.
