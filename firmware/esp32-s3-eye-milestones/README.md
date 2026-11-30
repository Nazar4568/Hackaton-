# ESP32-S3-EYE firmware milestones

Six standalone ESP-IDF projects document the development of the Smart Campus Room Assistant firmware. Each numbered directory can be copied and built on its own. It contains the application sources, build configuration and, where applicable, the ESP32-S3 model and the ESP-DL compatibility patch for that milestone.

| Milestone | What changed |
| --- | --- |
| [01 · Network diagnostics](01-netdiag/README.md) | Isolated Wi-Fi, DHCP, DNS, raw TCP and optional MQTT authentication in Velxio. |
| [02 · Camera and MQTT](02-mqtt-dns/README.md) | Integrated VGA camera capture, LCD preview and single-pass, full-frame Pico S8 v1 inference. MQTT announces status and receives commands. |
| [03 · People telemetry](03-people/README.md) | Published the latest fresh people count every ten seconds. This milestone uses the interim people-only payload. |
| [04 · Room Check](04-room-check/README.md) | Added fresh-frame checks triggered by `run_check`, request deduplication and `occupied` replies. |
| [05 · Audio and full telemetry](05-audio/README.md) | Restored PCM16 microphone capture, RMS noise and FFT-based hum measurements. |
| [06 · Room Check with photo](06-photo/README.md) | Added brightness and JPEG delivery for a valid check in which the detector reports zero people. |

## Build on Windows

1. Install [ESP-IDF 5.5.4 for ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/windows-setup.html) and Git for Windows. Open the ESP-IDF PowerShell environment.
2. Open one numbered project and run `.\build.ps1`. On first configure, milestones 02–06 download their dependencies from the [Espressif Component Registry](https://components.espressif.com/) and verify the SHA-256 of each archive. The script builds for `esp32s3` and enables `VELXIO_SCALAR` for the detector projects.
3. Upload that project's `build/firmware.bin` to an ESP32-S3-EYE project in Velxio. The merged image starts at flash offset `0x0` and contains the bootloader, partition table and application. The model is embedded in milestones 02–06.

Each project directory also contains its ready-to-upload firmware image with empty MQTT credentials. The image hashes are listed in [BUILD-RESULTS.md](BUILD-RESULTS.md).

On Windows, use a short checkout path such as `C:\src\eye` to leave room for the paths of generated object files.

The included `main/secrets.h.example` leaves passwords and MQTT credentials empty. For an authenticated build, copy it to `main/secrets.h`, set the private values locally and rebuild. Keep this header and the resulting private binary outside version control.

With the example room ID, the MQTT topic prefix is `aau-hack-ping_india/rooms/a-2-14/`. For milestones 04–06, publish `{"v":1,"cmd":"run_check","requestId":"chk-1"}` to `cmd` and observe the matching request ID on `event`. Read `status` for the device state and `telemetry` for the periodic measurements supported by that milestone.

## Reproducible dependencies

ESP-IDF is installed separately. Each detector project pins ESP-DL 3.3.14, `pedestrian_detect` 0.3.2, `dl_fft` 0.8.0, `esp_new_jpeg` 1.0.2, `esp32-camera` 2.1.6 and `esp_jpeg` 1.3.2. Dependencies are unpacked into the ignored `.deps/` folder. If you already have the exact registry ZIPs, set `EYE_COMPONENT_ARCHIVE_DIR` to their directory to build from those archives. The same SHA-256 checks apply.

The ESP-DL patches were extracted from the original working projects. Milestones 02–03 use the first patch set. Milestones 04–06 also include checked inference and preprocessing used by Room Check. The ESP32-S3 Pico S8 v1 model snapshots match the model in the pinned Espressif archive. The original Espressif licenses accompany the patches and model.

The original prototype first used the network diagnostic to isolate connection failures in Velxio. The application milestones then added the camera and detector, periodic telemetry, command-driven checks, audio and photo delivery in that order. See [build and runtime results](BUILD-RESULTS.md) for the verification status of this export.
