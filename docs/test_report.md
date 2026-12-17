# Phase 1 Verification Report

## Purpose

This report records the Phase 1 hardware and firmware verification performed for the ESP32 ML-KEM-768 Side-Channel Analysis project.

The phase establishes a validated firmware and development environment baseline. It does not include ML-KEM-768 implementation or power side-channel measurement.

## Test Environment

| Item | Value |
| --- | --- |
| Board style | Generic ESP32 DevKit-style board |
| Chip | ESP32-D0WD-V3 |
| Silicon revision | v3.1 |
| CPU cores | 2 |
| Runtime CPU frequency | 160 MHz |
| Maximum chip frequency | 240 MHz |
| Crystal | 40 MHz |
| Physical flash | 4 MB |
| USB-to-UART bridge | Silicon Labs CP2102 |
| Serial interface | USB |
| Serial baud rate | 115200 |
| GPIO test pin | GPIO18 |
| Framework | ESP-IDF 5.4.0 |
| esptool | 4.5.1 |
| PlatformIO Core | 6.2.0 |
| PlatformIO Espressif32 platform | 6.10.0 |
| Xtensa toolchain | 14.2.0+20241119 |

## Test Methodology

The test sequence was:

1. Identify the connected chip with esptool.
2. Build the `esp32dev` PlatformIO environment.
3. Upload the firmware to the board.
4. Open the serial monitor at 115200 baud.
5. Reset or power-cycle the board.
6. Observe startup, chip, heap, flash, and GPIO messages.
7. Observe GPIO18 state changes and readback messages.

The firmware uses `GPIO_MODE_INPUT_OUTPUT`, allowing `gpio_get_level()` to read back the output state.

## Test Results

| Test | Expected result | Actual result | Status |
| --- | --- | --- | --- |
| ESP32 identification | Correct chip identified | ESP32-D0WD-V3, revision 3.1 | PASS |
| CPU cores | 2 | 2 | PASS |
| Flash detection | 4 MB | 4 MB | PASS |
| Firmware compilation | Successful | Successful | PASS |
| Firmware upload | Successful | Successful | PASS |
| Serial communication | Working at 115200 | Working | PASS |
| Heap reporting | Values reported | Values reported | PASS |
| GPIO initialization | Successful | Successful | PASS |
| GPIO HIGH/LOW switching | Alternating states | Alternating states observed | PASS |
| GPIO readback | Correct logic state | Correct HIGH/LOW states observed | PASS |

## Recorded Results

### esptool Identification

```text
Chip is ESP32-D0WD-V3 (revision v3.1)
Features: WiFi, BT, Dual Core, 240MHz
Crystal is 40MHz
Detected flash size: 4MB
```

### Runtime Firmware Information

```text
Chip model: ESP32
Chip revision: 301
CPU cores: 2
Available free heap: 305284 bytes
Minimum free heap: 305284 bytes
Flash capacity: 4194304 bytes
```

The heap values are observations from the recorded test run and are not guaranteed values for every execution.

### GPIO Behavior

The firmware:

- Starts GPIO18 LOW.
- Waits approximately one second.
- Sets GPIO18 HIGH.
- Reads back and reports HIGH.
- Waits approximately one second.
- Sets GPIO18 LOW.
- Reads back and reports LOW.
- Repeats continuously.

The complete LOW-HIGH-LOW cycle is approximately two seconds. The test does not represent a 1 Hz square wave.

### Flash Configuration

The ESP-IDF configuration uses:

```text
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHSIZE="4MB"
```

The boot log identifies the factory application partition as 1 MB. This partition size is not the physical flash capacity.

## Known Limitations

- Independent electrical GPIO voltage verification using a multimeter has not been recorded.
- GPIO verification is based on firmware readback and serial observation.
- Heap values are run-specific observations.
- No additional timing precision or performance measurements were recorded.
- No side-channel measurement has been performed.
- No ML-KEM-768 implementation has been added.
- The exact board manufacturer and module marking were not independently verified.

## Final Phase 1 Assessment

Phase 1 passed the recorded hardware and firmware verification tests:

- The correct ESP32-D0WD-V3 chip and revision were identified.
- Two CPU cores were reported.
- The physical flash capacity was identified as 4 MB.
- The firmware compiled, uploaded, and executed successfully.
- Serial communication operated at 115200 baud.
- Runtime heap and flash information was reported.
- GPIO18 was initialized and switched between LOW and HIGH.
- GPIO readback observed the expected states.

The result establishes a verified hardware and firmware baseline for subsequent ML-KEM-768 development. It does not establish side-channel leakage, cryptographic correctness, or NIST compliance.
