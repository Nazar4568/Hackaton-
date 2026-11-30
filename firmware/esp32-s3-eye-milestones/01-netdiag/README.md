# 01 · Network diagnostics

The board associates with Wi-Fi, waits for DHCP, reports the route and DNS servers, and tests DNS and raw TCP connections. It also attempts MQTT authentication when local credentials are supplied.

Open the Serial monitor and look for the [WIFI], [ROUTE], [DNS], [TCP], and [MQTT] diagnostics. With the example credentials the MQTT authentication probe is skipped.

## Build and run

From an activated ESP-IDF 5.5.4 PowerShell, run `.\build.ps1` in this folder. The ESP-IDF SDK supplies all dependencies for this diagnostic build.

Upload the resulting `build/firmware.bin` to the ESP32-S3-EYE in Velxio. It is a merged image for flash offset `0x0`.

For private MQTT testing, copy [the empty template](main/secrets.h.example) to `main/secrets.h`, supply local credentials and rebuild.
