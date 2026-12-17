# ESP32 ML-KEM-768 Side-Channel Analysis

## Project Overview

This repository contains an ESP32 firmware project for developing and validating an ML-KEM-768 implementation for future power side-channel analysis research.

The project uses PlatformIO with ESP-IDF 5.4.0 and C. The current work is intentionally limited to Phase 1 hardware and firmware verification. The immediate objective is to establish a validated, reproducible ML-KEM-768 implementation on ESP32. The long-term research objective is power side-channel analysis of that implementation.

No side-channel measurements or instrumentation are part of the current phase.

## Research Motivation

Post-quantum cryptographic implementations must be assessed not only for correctness but also for their behavior when executed on physical devices. Power side-channel analysis can reveal information about secret-dependent operations through measurements of the device's power consumption.

This project first establishes a controlled ESP32 development environment and a verified firmware baseline. That baseline is required before ML-KEM-768 integration and any future measurement instrumentation.

## Project Objectives

### Immediate objective

- Establish a reproducible ESP32 development environment.
- Verify ESP-IDF firmware compilation, upload, execution, and serial communication.
- Identify the hardware and report runtime chip, heap, and flash information.
- Verify GPIO18 output switching and input readback.
- Provide a stable baseline for later ML-KEM-768 implementation.

### Long-term objective

- Implement ML-KEM-768 on ESP32.
- Study power side-channel leakage from the implementation.
- Develop repeatable measurement and analysis procedures.

The repository does not currently claim ML-KEM-768 implementation, NIST compliance, or side-channel measurement results.

## Hardware Requirements

- ESP32 DevKit-style development board.
- Verified chip: ESP32-D0WD-V3.
- USB cable with data capability.
- USB-to-UART bridge: Silicon Labs CP2102.
- Serial port available to the host system.
- GPIO18 available for the verification test.

The exact board manufacturer and module marking were not independently verified. The board is treated as a generic ESP32 DevKit-style board.

## Software Requirements

- Ubuntu Linux development environment.
- Visual Studio Code.
- PlatformIO IDE extension for VS Code.
- PlatformIO Core 6.2.0.
- PlatformIO Espressif32 platform 6.10.0.
- ESP-IDF 5.4.0.
- Xtensa ESP32 GCC toolchain 14.2.0+20241119.
- esptool 4.5.1.
- Linux kernel support for the Silicon Labs CP2102 bridge.

## Current Development Status

Phase 1 hardware and firmware verification is complete:

- PlatformIO project created.
- ESP-IDF 5.4.0 configured.
- Firmware compiled successfully.
- Firmware uploaded successfully.
- Firmware executed successfully.
- Serial communication operated at 115200 baud.
- ESP32-D0WD-V3 was identified.
- Heap and flash information were reported.
- GPIO18 was configured for input and output.
- GPIO18 HIGH/LOW switching was observed.
- GPIO input readback returned the expected states.

The repository is currently at a hardware-verification baseline. ML-KEM-768 and side-channel instrumentation have not been integrated.

## Hardware Specifications

| Item | Verified value |
| --- | --- |
| Board style | Generic ESP32 DevKit-style board |
| Chip | ESP32-D0WD-V3 |
| Silicon revision | v3.1 |
| CPU architecture | Xtensa LX6 |
| CPU cores | 2 |
| Runtime CPU frequency | 160 MHz |
| Maximum supported frequency | 240 MHz |
| Crystal | 40 MHz |
| Physical SPI flash | 4 MB |
| USB-to-UART bridge | Silicon Labs CP2102 |
| Serial baud rate | 115200 |
| GPIO test pin | GPIO18 |

The 4 MB physical flash capacity is distinct from the 1 MB factory application partition reported by the boot log.

## Firmware Functionality

`app_main()` performs the following operations:

1. Logs the firmware startup message.
2. Identifies the chip model, revision, and core count.
3. Reports available free heap and minimum free heap.
4. Reports physical flash capacity.
5. Configures GPIO18 as input/output.
6. Starts GPIO18 at LOW.
7. Waits approximately one second.
8. Sets GPIO18 HIGH and reads the resulting level.
9. Waits approximately one second.
10. Sets GPIO18 LOW and reads the resulting level.
11. Repeats the HIGH/LOW sequence.

The complete LOW-HIGH-LOW cycle takes approximately two seconds. This is not a 1 Hz square wave because the state interval is approximately one second and the full cycle is approximately two seconds.

GPIO failures use fail-stop behavior. An output failure in the toggle loop logs an error and returns from `app_main()`.

## Repository Structure

```text
esp32-mlkem-sca/
├── README.md
├── platformio.ini
├── sdkconfig.esp32dev
├── CMakeLists.txt
├── .gitignore
├── .vscode/
│   └── extensions.json
├── src/
│   ├── main.c
│   └── CMakeLists.txt
├── include/
├── lib/
├── test/
└── docs/
    ├── hardware.md
    ├── firmware_design.md
    ├── test_report.md
    └── development_environment.md
```

The PlatformIO build directory (`.pio/`) is generated and ignored by Git.

## Installation and Environment Setup

1. Install Visual Studio Code.
2. Install the PlatformIO IDE extension.
3. Install PlatformIO Core and ensure its executable environment is available.
4. Connect the ESP32 board through USB. On the tested Ubuntu environment, the Linux kernel automatically recognised the CP2102 bridge; no separate CP2102 driver installation was required.
5. Identify the serial device by checking the kernel messages and available USB serial devices, for example with `dmesg | grep -i cp210x` and `ls -l /dev/ttyUSB*`.
6. Confirm that the serial device is visible, for example as `/dev/ttyUSB0`.
7. Open the repository in VS Code.

The project uses the ESP-IDF framework through PlatformIO. No external application library or cryptographic dependency is required for Phase 1.

## Build Instructions

From the repository root, run:

```sh
~/.platformio/penv/bin/pio run -e esp32dev
```

This builds the `esp32dev` PlatformIO environment using ESP-IDF.

## Firmware Upload Instructions

Connect the board and run:

```sh
~/.platformio/penv/bin/pio run -e esp32dev -t upload
```

The current project configuration uses `/dev/ttyUSB0`. On another system, update `upload_port` and `monitor_port` in `platformio.ini` to the applicable serial device.

## Serial Monitoring Instructions

Run:

```sh
~/.platformio/penv/bin/pio device monitor -e esp32dev
```

The configured monitor speed is 115200 baud. If the serial device differs from `/dev/ttyUSB0`, update the project configuration or select the applicable port for the monitor.

## GPIO Verification Procedure

1. Build and upload the firmware.
2. Open the serial monitor at 115200 baud.
3. Reset or power-cycle the board.
4. Confirm the startup, chip, heap, and flash messages.
5. Confirm that GPIO18 starts at LOW.
6. Observe the serial readback sequence:
   - `GPIO18 state: HIGH`
   - `GPIO18 state: LOW`
7. Confirm that the states alternate approximately once per second.
8. Confirm that the full LOW-HIGH-LOW sequence takes approximately two seconds.

The firmware uses `GPIO_MODE_INPUT_OUTPUT` so `gpio_get_level()` can verify the configured output state.

## Development Roadmap

1. **Phase 1 — PlatformIO environment and ESP32 verification:** Complete.
2. **Phase 2 — ML-KEM-768 implementation and integration:** Planned.
3. **Phase 3 — Cryptographic functional validation:** Planned.
4. **Phase 4 — Side-channel measurement preparation:** Planned.
5. **Phase 5 — Final validation and documentation:** Planned.

No side-channel measurement work is included in the current phase.

## Known Limitations

- The project is not yet an ML-KEM-768 implementation.
- No side-channel measurements have been performed.
- GPIO state verification uses firmware readback; independent electrical voltage verification with a multimeter has not been recorded.
- Heap values are observations from a recorded execution and are not guaranteed for every run.
- The exact board manufacturer and module marking were not independently verified.
- The serial device name can differ between systems.

## Future Work

- Integrate ML-KEM-768 in a controlled, testable manner.
- Add correctness tests for the cryptographic implementation.
- Define measurement-trigger and synchronization interfaces.
- Develop repeatable power trace acquisition procedures.
- Analyze and report side-channel results.

No NIST compliance claim is made at this stage.
