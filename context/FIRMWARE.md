# Campus Room Assistant — ESP32-S3-EYE firmware

The ESP32-S3-EYE counts people from its OV2640 camera and monitors room noise and low-frequency hum from its onboard microphone. Inference and audio analysis run on the board. The LCD previews the camera image, and the Serial Monitor reports a count and the latest audio measurements once per camera cycle.

## Release status

| Status | Scope |
| --- | --- |
| Implemented | 640×480 RGB565 capture every 15 seconds, native 224×224 center crop, one ESP-DL inference per frame, LCD preview, and concurrent 16 kHz audio with RMS and FFT. |
| Verified | Local ESP-IDF 5.5.4 build, merged flash layout, embedded model, and application image integrity. Earlier fixed-image scalar inference completed with matching outputs across software audio modes. The host audio self-test passed independently of I2S. |
| Experimental | Live VGA capture, LCD preview, inference, and microphone capture running together in Velxio. Long-distance detection gains and real DMA behavior still require a runtime test. |
| Planned | A repeatable empty/occupied scene test, distance and edge-of-frame evaluation, hardware audio calibration, and LCD detection overlays if required. |

The firmware does no network publishing, raw audio recording, or image storage. The separate training and evaluation projects in the repository are independent of this deployment.

## Upload to Velxio

Use the existing **[merged firmware.bin](build/firmware.bin)**. The application already contains the model and configuration.

1. Open the [ESP32-S3-EYE camera/LCD workspace](https://velxio.dev/example/esp32-s3-eye-camera-lcd) and verify the board is **ESP32-S3-EYE**.
2. Select **File → Upload firmware** and choose `build/firmware.bin` from this project directory.
3. Press **Simulate** or **Run**, then open the Serial Monitor. The UART console uses 115200 baud. Upload mode requires no compilation, partition selection, or separate model upload.
4. Watch for a `[RESULT]` line after the first capture and further results on a 15-second device-time schedule. Verify `resolution=640x480`, a refreshed LCD preview, valid timing fields, and increasing `frames_rx`. If the workspace exposes camera or microphone input controls, select the intended input and grant any requested permission.
5. With an input source that can be changed, place a person within the center of the frame and compare with a controlled empty scene. A detected count of zero is valid. For audio, check that normal and louder sounds change `noise_db_uncal`, and that a steady tone near 62.5 Hz changes `hum` after a fresh FFT window.

The image is a raw merged flash image for offset `0x0`. Its size is **1,383,904 bytes** and its SHA-256 is `97fe68d18125f5e28258a2c56ca6569b3c2edffaaedd1890ed337936b949a343`. Each segment was compared byte-for-byte against the corresponding build output. The application checksum and validation hash were valid, and the partition table decoded successfully. [Velxio board and firmware image formats](https://velxio.dev/docs/ci/velxio-toml/)

| Flash offset | Segment | File size |
| --- | --- | ---: |
| `0x0000` | ESP32-S3 bootloader | 20,832 bytes |
| `0x9000` | Partition table | 3,072 bytes |
| `0x10000` | Factory application with packed ESP-DL model | 1,318,368 bytes |

## Hardware and configuration

| Resource | Current configuration |
| --- | --- |
| MCU | ESP32-S3, two Xtensa LX7 cores, 240 MHz CPU setting |
| Flash and partitions | 8 MiB, DIO at 40 MHz. NVS at `0xA000` (20 KiB), PHY init at `0xF000` (4 KiB), factory app at `0x10000` (4 MiB). |
| PSRAM | 8 MiB octal at 80 MHz with capability-aware allocation. Camera direct PSRAM DMA is disabled. |
| OV2640 camera | DVP through LCD_CAM. XCLK GPIO15 at 16 MHz, PCLK GPIO13, VSYNC GPIO6, HREF GPIO7. D0–D7 are GPIO11, 9, 8, 10, 12, 18, 17, 16. SCCB SDA GPIO4 and SCL GPIO5. Sensor reset and power-down pins are unused. |
| ST7789 display | 240×240 RGB565, SPI3 at 40 MHz. SCLK GPIO21, MOSI GPIO47, DC GPIO43, CS GPIO44, backlight GPIO48. No software-controlled reset pin. |
| Digital microphone | I2S0 standard Philips master RX. BCLK GPIO41, WS GPIO42, DIN GPIO2 with pull-down. MCLK and DOUT are unused. |
| Console | UART0 at 115200 baud with secondary USB Serial/JTAG enabled. The firmware releases GPIO43/44 to the LCD while preserving the UART0 FIFO used by Velxio. On hardware use USB Serial/JTAG after LCD initialization. |
| Build flags | ESP-IDF 5.5.4, `IDF_TARGET=esp32s3`, `-O2`, `VELXIO_SCALAR=ON`, `EYE_BENCHMARK=OFF`, `EYE_BENCHMARK_SYNTHETIC=OFF`. |

Board hardware references are available in the [ESP32-S3-EYE user guide](https://docs.espressif.com/projects/esp-board-manager/en/latest/references/boards/esp32_s3_eye.html) and [Espressif board selection guide](https://docs.espressif.com/projects/esp-techpedia/en/latest/esp-friends/get-started/board-selection.html).

## Architecture and scheduling

```mermaid
flowchart LR
    subgraph C0["Core 0 — ESP-IDF main task"]
        CAM["OV2640 / LCD_CAM"] --> FB["Single RGB565 frame in PSRAM"]
        FB --> ROI["Native 224×224 center crop"]
        ROI --> MODEL["RGB888 → INT8 → Pico S8 v1"]
        MODEL --> COUNT["Postprocessing and people count"]
        FB --> LCD["240×180 preview → SPI3 DMA → LCD"]
    end
    subgraph C1["Core 1 — eye_audio"]
        MIC["Microphone / I2S0 DMA"] --> PCM["Left slot → signed PCM16"]
        PCM --> RMS["RMS update every second"]
        PCM --> FFT["2048-point FFT about every 5 s"]
        RMS --> AUDIO["Latest audio snapshot"]
        FFT --> AUDIO
    end
    COUNT --> LOG["Structured RESULT line"]
    LCD -. "DMA completes before result" .-> LOG
    AUDIO --> LOG
```

| Task | CPU and pacing |
| --- | --- |
| `app_main` | Pinned to core 0 with a 12 KiB stack. Loads the model once, initializes camera and LCD, and starts audio. The first capture begins immediately. Later slots use `esp_timer_get_time()` and FreeRTOS delays. Missed slots are skipped and reported. |
| ESP-DL inference | Runs synchronously on core 0 with `RUNTIME_MODE_SINGLE_CORE`. This keeps the model on one core while the audio task runs on the other. |
| `eye_audio` | Pinned to core 1, priority `tskIDLE_PRIORITY + 1`, 4 KiB stack. Blocks on I2S DMA reads with a 120 ms timeout. Publishes a snapshot through a short critical section. |
| DMA and interrupts | Camera uses LCD_CAM/GDMA, LCD uses SPI3 DMA, I2S0 uses RX DMA. The LCD completion callback releases a semaphore. The I2S overflow callback counts dropped stereo frames. |

### Project layout

| Path | Contents |
| --- | --- |
| [`main/main.cpp`](main/main.cpp) | Model initialization, camera setup and frame ownership, crop and color conversion, inference, scheduling, Serial results, and optional benchmark harness. |
| [`main/eye_display.cpp`](main/eye_display.cpp) | ST7789 setup, GPIO handover, preview scaling and DMA synchronization. |
| [`main/audio_monitor.cpp`](main/audio_monitor.cpp), [`audio_rms.hpp`](main/audio_rms.hpp), [`audio_analysis.cpp`](main/audio_analysis.cpp) | I2S DMA capture and validation, integer RMS and FFT processing. |
| [`main/Kconfig.projbuild`](main/Kconfig.projbuild) | Configurable audio hum band. |
| [`main/idf_component.yml`](main/idf_component.yml), [`components/`](components/) | Pinned vendored components and model. ESP-DL 3.3.14, pedestrian_detect 0.3.2, esp32-camera 2.1.6, dl_fft 0.8.0, esp_new_jpeg 1.0.2, esp_jpeg 1.3.2. The audio monitor uses its own FFT implementation. |
| [`CMakeLists.txt`](CMakeLists.txt), [`sdkconfig.defaults`](sdkconfig.defaults), [`partitions.csv`](partitions.csv) | Build switches, defaults, and flash layout. |
| [`build/`](build/) | Generated config, image, manifest, ELF and linker map. Earlier scheduled, combined, audio-only and optimized builds remain in sibling project directories. |

## Camera, model and preview

- The camera requests `FRAMESIZE_VGA` (640×480) in big-endian RGB565, with `fb_count=1`, `CAMERA_FB_IN_PSRAM` and `CAMERA_GRAB_WHEN_EMPTY`. Each accepted frame must have the configured dimensions, format and exactly 614,400 bytes.
- The main task retains the frame between slots. Returning it arms the driver for the next capture. If the first queued frame is older than the request, it is returned and replaced. The frame stays owned by the main task through inference and preview.
- Inference uses the central 224×224 pixels at source offset (208, 128). Each pixel is expanded from RGB565 to RGB888 once and fed through the ESP-DL preprocessor for INT8 quantization. The model input is checked at startup for shape `[1, 224, 224, 3]` and INT8 type. The 1:1 crop retains source pixel detail, with detection coverage confined to the center of the frame.
- The application embeds Espressif's pretrained `pedestrian_detect_pico_s8_v1.espdl` model in flash read-only data. The Pico postprocessor decodes the box and score outputs, filters by the default score threshold (0.7), and applies non-maximum suppression (0.5). The result count is the number of retained detections. LCD overlays and per-detection scores are absent from this build. [Official pedestrian detection component](https://components.espressif.com/components/espressif/pedestrian_detect)
- The LCD samples the full frame into a 240×180 preview with 30-pixel black bars on top and bottom. It renders once per accepted frame, after inference. Each 16-row stripe is sent from a reusable DMA-capable SRAM buffer. The next stripe waits for completion. A submission failure or timeout disables the preview and leaves the capture loop running.

### Scalar convolution fallback

The development failure occurred after successful model loading and RGB preprocessing. Velxio stopped at `Conv_0` with a cache error on the optimized PIE/SIMD path. The reference convolution moved execution past that layer. The current build uses a shared fallback throughout the model, with `GlobalAveragePool` included in the generated operator registry.

- `VELXIO_SCALAR=ON` selects ESP-DL's portable ESP32-S2 kernel set during kernel generation and disables the PIE boost macro. The application, model layout and chip target remain ESP32-S3.
- The convolution template unpacks the official model's 16-lane INT8 weights into the portable convolution or depthwise layout in temporary PSRAM. It dispatches the portable kernel with the original tensor shapes, values, quantization parameters, bias and activation. The stored weights are unchanged.
- The shim checks the supported layout before executing. It expects single-task symmetric INT8 with a per-tensor filter exponent, and supports the compatible dense and depthwise layouts used by this model. It reports and aborts on an unsupported layout or temporary allocation failure. `VELXIO_SCALAR=OFF` restores the native S3 kernel selection for a separate hardware build. Hardware acceleration performance still requires measurement on the board.

See the [kernel generator](components/espressif__esp-dl/cmake/compile_finalize.cmake) and [convolution template](components/espressif__esp-dl/dl/module/include/dl_module_conv.hpp).

## Audio processing

| Stage | Behavior |
| --- | --- |
| Capture and alignment | 16 kHz standard I2S, two 32-bit slots per stereo frame. The DSP uses the left slot only and sign-extends bits 31:16 to signed INT16. Compile-time vectors check the conversion at the signed limits. |
| DMA | Four descriptors with 480 stereo frames each, 3,840 bytes per block and about 30 ms per read at the configured rate. Reads run continuously, including during inference. Raw audio is used only in working memory. |
| RMS and level | A 64-bit sum of squared PCM samples accumulates per window. Once a second the task computes `120 + 10 × log10(mean square / 32768²)`. The 120 dB offset assumes a nominal microphone sensitivity of −26 dBFS at 94 dB SPL. The result is an uncalibrated estimate. Below 50 dB is `NORMAL`, and 50 dB or above is `LOUD`. |
| FFT and hum | The task collects 2,048 consecutive samples (128 ms) on demand, removes the mean, applies a Hann window and computes a floating-point radix-2 FFT. Window, twiddle and bit-reversal tables are generated once. The next FFT is scheduled 5 seconds after the last completes. |
| Hum normalization | `hum` is one-sided power in the configured band divided by the total non-DC spectral power. The default band is 45–75 Hz, with 7.8125 Hz per bin. The result is a fraction from 0 to 1. |
| Validity | No samples, read gaps, overflows, and constant PCM make the affected measurements unavailable. Hum is updated separately from RMS. A recent valid hum result can be retained across RMS windows. Snapshots older than two seconds are invalidated. |

The standalone host test checks zero and empty RMS cases, a 62.5 Hz in-band tone, and a DC-offset 1 kHz tone with a wrapped buffer. It passed with the expected dominant frequencies and reported normalized full-scale band power of 0.119211 for the 1 kHz case. The release does not run this test or substitute a tone when the microphone fails. Its Serial output reports noise and hum rather than peak or dominant frequency.

## Optimizations and measurements

| Change | Impact and evidence |
| --- | --- |
| One result per camera cycle, application log level set to ERROR | Reduces recurring Serial traffic. The scheduled build printed audio every second plus multiple camera-cycle lines. Bootloader startup logs remain visible. |
| 256 → 480 stereo frames per blocking DMA read | Nominal reads fall from 62.5 to 33.3 per second (47% fewer). DMA descriptor count changed from six to four, giving 96 → 120 ms of nominal buffered audio. The synthetic host benchmark also recorded 404 → 217 block calls over its run. |
| 64-bit integer RMS, a float log once per window, and an FFT roughly every five seconds | The earlier scheduled firmware calculated an FFT with its one-second display/report update and copied samples continually into a ring. The optimized task copies only the FFT window it needs. Buffer reuse and precomputation avoid recurring FFT allocations and table generation. |
| VGA crop and one LCD update per valid frame | The inference stage converts 50,176 pixels per frame versus 57,600 in the previous 240×240 build. The preview samples directly from RGB565 with a reused stripe. The model still executes once per frame at 224×224. |
| Performance compiler configuration | The current application compile commands use `-O2`. Archived host profiling attributed 99.01% of model run time to convolution. |

The following is a **fixed-image benchmark of the preceding optimized build** in Espressif QEMU. Software-generated audio was delivered at simulated 16 kHz. The QEMU wall times measure the host interval surrounding each inference. The separate host results are native reference-model medians. Neither environment exercises Velxio camera/LCD or live microphone DMA.

| Audio mode | Frames/block | QEMU guest inference (ms) | QEMU host wall (ms) | Native host median (ms) |
| --- | ---: | ---: | ---: | ---: |
| Off | — | 1,138.02 | 1,146.71 | 269.82 |
| Capture only | 256 | — | — | 305.33 |
| Capture + RMS | 256 | — | — | 338.21 |
| Capture + RMS + FFT | 256 | 1,067.47 | 1,073.49 | 373.97 |
| Capture only | 480 | 920.18 | 925.35 | 330.35 |
| Capture + RMS | 480 | 943.01 | 948.92 | 308.21 |
| Capture + RMS + FFT | 480 | 1,028.92 | 1,036.32 | 291.60 |

Each recorded QEMU case detected three people on the same fixture and matched the baseline tensor CRC `97a5061b`. Synthetic audio counters reported zero overruns and dropped frames. For the full audio workload, 256 → 480 reduced the measured QEMU guest time by about 3.6% in this run and the native host median by about 22%. There is no saved equivalent timing for the complete pre-optimization release or for end-to-end VGA in Velxio, so these measurements isolate the available benchmark cases. [QEMU results](../../artifacts/eye-qemu/optimized-bench-results.txt) · [Host results](../../artifacts/eye-opt-bench/host-results.txt)

## Memory and ownership

| Allocation | Size and lifetime |
| --- | --- |
| Camera image payload | 614,400 bytes in PSRAM through the camera driver, up from 115,200 bytes at 240×240. Camera DMA staging and metadata are additional. |
| RGB888 model input staging | 150,528 bytes, allocated once and 16-byte aligned in PSRAM. The ESP-DL tensor storage is separate and persists with the model. |
| Model and convolution unpacking | The packed 435,440-byte model resides in application flash. The convolution shim uses one temporary expanded weight buffer in PSRAM at a time and releases it when the operator returns. |
| LCD | One 7,680-byte internal DMA stripe. The camera frame is never handed directly to LCD DMA. |
| Audio | 15,360 bytes of I2S DMA payload across four descriptors, plus driver overhead. Reusable application storage comprises a 3,840-byte read block, 4,096-byte PCM window and 36 KiB of FFT work arrays and tables. |
| Linker footprint | The VGA map reports 16,384 bytes static IRAM and 134,763 bytes combined static D/IRAM. The scheduled build measured 120,567 bytes static D/IRAM. The factory app partition is 4 MiB with about 69% free in this build. |

Static linker usage and buffer sizes do not give the live heap available after sensor and model initialization. The `SRAM` and `PSRAM` fields measure the free 8-bit-capable heap at each result. Live VGA heap measurements are pending.

## Build locally

Install the official ESP-IDF **v5.5.4** toolchain with ESP32-S3 support. Activate an ESP-IDF PowerShell environment on Windows, or source your installation's `export.sh` on Linux/macOS. Start the commands below at the repository root. [ESP-IDF setup](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/)

```sh
cd embedded/esp32-s3-eye-vga
idf.py --version
idf.py -D IDF_TARGET=esp32s3 -D VELXIO_SCALAR=ON -D EYE_BENCHMARK=OFF -D EYE_BENCHMARK_SYNTHETIC=OFF merge-bin -f raw -o firmware.bin
```

The bundled component directories and model are used by the manifest. `merge-bin` builds the application first and creates `build/firmware.bin`. For a fresh checkout, the default settings come from `sdkconfig.defaults`. If reusing a configured worktree, check `sdkconfig` for local overrides before building. Keep separate build directories for experiments so that a known image remains available.

## Serial format and diagnosis

The regular result line has this structure. Placeholders are replaced at runtime.

```text
[RESULT] | frame=<id> | resolution=<width>x<height> | people=<count> | preprocess_ms=<ms> | inference_ms=<ms> | noise_db_uncal=<dB> | noise_state=<NORMAL|LOUD|NA> | hum=<fraction> | frames_rx=<total> | dropped=<total> | overruns=<total> | SRAM=<free> KB | PSRAM=<free> MB
```

| Fields or errors | Interpretation |
| --- | --- |
| `frame`, `resolution`, `people` | Frame counts scheduled capture attempts. Resolution comes from the frame returned by the driver. People is the final post-NMS count. `NA` means the measurement is unavailable. |
| `preprocess_ms`, `inference_ms` | Preprocessing includes ROI conversion and model input preparation. Inference times the model call alone. Capture, postprocessing and LCD time are outside both values. |
| `noise_db_uncal`, `noise_state`, `hum` | Latest valid audio snapshot, which can lag the frame. The noise level is an uncalibrated estimate and hum is a band-power fraction. |
| `frames_rx`, `dropped`, `overruns` | Cumulative I2S stereo frames read, stereo frames dropped by RX queue overflow and overflow events. Timeouts and gaps are reported separately. |
| `SRAM`, `PSRAM` | Free internal and external heap. The calculations use KiB and MiB despite the short `KB` and `MB` labels. |
| `[CAMERA]` | `capture_timeout` means the driver returned no frame. `invalid_frame` includes actual dimensions, format and byte count. `schedule_overrun` records skipped capture slots. A camera-init failure stops the main pipeline. |
| `[AUDIO]` | `no_samples`, `capture_gap`, `constant_zero`, `constant_pcm` or a driver or task startup error indicate invalid input. Check source availability and compare counters between result lines. |
| `[LCD]`, `[SYSTEM]` | An LCD error disables further preview updates. A system-init error identifies an invalid model input, RGB staging allocation failure, or unavailable camera. |

## Known limitations and remaining tests

- The published Velxio webcam path draws into a 320×240 canvas and encodes JPEG, with a possible further downscale to fit its transport budget. A 640×480 frame reported by the driver therefore cannot establish higher source detail. The specific S3-EYE backend still needs a test with a known resolution chart or fine pattern. [Velxio webcam pipeline](https://github.com/davidmonterocrespo24/velxio/blob/dbd3e27df794b84ff975c2edb31de94c870b80d4/frontend/src/hooks/useWebcamFrames.ts)
- The native crop discards the edges of the camera view. Measure detection at known distances inside the crop and document missed targets near its boundary. The fixed-image benchmark alone cannot establish live detection accuracy.
- Confirm sustained camera, LCD, ESP-DL and live microphone operation on the same target. Record measured frame delivery, inference time, heap headroom, audio gaps and DMA overruns. Espressif QEMU did not support the camera on the tested setup.
- Confirm physical microphone channel alignment and level calibration; validate on-device hum under known quiet, noise and tone inputs. Any later LCD overlays or network integration require separate testing.
