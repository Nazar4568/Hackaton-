# Build and runtime verification

## Clean builds

The six projects were built independently on Windows with `build.ps1`, ESP-IDF 5.5.4 and the ESP32-S3 toolchain. Each test used a separate copy of its numbered project directory. The copies started without generated `sdkconfig`, build outputs or dependency trees. Milestones 02–06 downloaded the pinned Espressif archives over HTTPS and applied their local ESP-DL patch during CMake configure.

The application sources, effective Kconfig settings and model assets were compared with the archived milestone projects. The checks verified the flash layout, partition-table MD5 and embedded application and bootloader checksums. Milestones 02–06 also contained the original model bytes inside the merged image.

CMake reported a long object path warning in the Windows verification directories. The affected builds completed successfully. The main README gives an example of a shorter checkout path.

| Project | Clean build | Merged BIN integrity | Size (bytes) | Merged BIN SHA-256 |
| --- | --- | --- | ---: | --- |
| `01-netdiag` | Pass | Pass | 808,704 | `ecf81676a4102ce834eef9a56b3cb39231acab771d454ed09d4c7105a3b57d58` |
| `02-mqtt-dns` | Pass | Pass | 1,952,912 | `34917eb67e099869f0cb9c2d606d5c7518b5568e6d38cbf9192c60b5596da830` |
| `03-people` | Pass | Pass | 1,954,240 | `4614da243158e933597fa1776e31bebe7186fe4098e4551d0e4b50e718e268ef` |
| `04-room-check` | Pass | Pass | 1,959,424 | `b16c5eaa08eeddc65a81e06346325389ece767d16bc2ca69d1879bfd58d8904e` |
| `05-audio` | Pass | Pass | 1,988,800 | `283ddf9510f2073f292905e4494d6975b1518d85976adbeb1fac8bec88716ef2` |
| `06-photo` | Pass | Pass | 2,005,120 | `629d8d0ae959d71d773b10008d55163ce0d9ef2ed0f1693bf9ba804ba4d58668` |

## Runtime tests

The rebuilt images were checked locally for binary integrity. No Velxio or board runtime tests were performed on these images during the export.

Earlier manual project tests reported working DHCP, DNS and raw TCP in Velxio after switching to the native ESP-IDF execution path. The team also reported successful MQTT command reception, people telemetry and an occupied Room Check response on earlier builds. Those observations apply to the earlier artifacts.
