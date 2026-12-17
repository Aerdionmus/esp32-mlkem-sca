# Hardware

## Development Board

The verified development board is a generic ESP32 DevKit-style board. The exact board manufacturer and module marking were not independently verified, so this document does not assign a manufacturer or module brand.

The board exposes an ESP32-D0WD-V3 chip through a USB serial interface. The USB-to-UART bridge is a Silicon Labs CP2102.

## Hardware Specification

| Item | Verified specification |
| --- | --- |
| Board style | Generic ESP32 DevKit-style board |
| Chip | ESP32-D0WD-V3 |
| Silicon revision | v3.1 |
| CPU architecture | Xtensa LX6 |
| CPU cores | 2 |
| Runtime CPU frequency | 160 MHz |
| Maximum chip frequency | 240 MHz |
| Crystal | 40 MHz |
| Physical SPI flash | 4 MB |
| USB-to-UART bridge | Silicon Labs CP2102 |
| Serial interface | USB |
| Serial baud rate | 115200 |
| GPIO test pin | GPIO18 |

The chip identification output reported:

```text
Chip is ESP32-D0WD-V3 (revision v3.1)
Features: WiFi, BT, Dual Core, 240MHz
Crystal is 40MHz
Detected flash size: 4MB
```

The runtime firmware reported the chip revision as `301`, which is the ESP-IDF integer representation of revision 3.1.

## Development Environment Version

The recorded development environment used PlatformIO Core 6.2.0. This version is also used by the project setup and test report documentation.

## ESP32-D0WD-V3

The ESP32-D0WD-V3 is a dual-core ESP32 SoC using the Xtensa LX6 architecture. The verified hardware has two CPU cores.

The runtime firmware operated at 160 MHz. The chip identification reports a maximum supported frequency of 240 MHz. These are distinct values: 160 MHz is the observed runtime frequency, while 240 MHz is the maximum chip frequency reported by esptool.

The 40 MHz crystal is the clock source identified by esptool.

## Physical Flash

The physical SPI flash capacity is 4 MB. This value was detected by esptool and was also reported by the firmware as 4194304 bytes.

The ESP-IDF flash configuration is:

```text
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHSIZE="4MB"
```

The current boot log identifies the factory application partition as 1 MB. The 1 MB application partition size is not the physical flash capacity; the physical flash remains 4 MB.

## USB-to-UART and Serial Interface

The board uses a Silicon Labs CP2102 USB-to-UART bridge. The host communicates with the board over USB at 115200 baud.

The tested Ubuntu environment automatically recognised the CP2102 bridge through the Linux kernel driver; no separate CP2102 driver installation was required.

On the current development machine, the serial device is `/dev/ttyUSB0`. Other Linux systems can assign a different device name. Users can identify the device by checking kernel messages, for example with `dmesg | grep -i cp210x`, and listing available USB serial devices with `ls -l /dev/ttyUSB*`.

## GPIO18 Selection

GPIO18 is used for the Phase 1 hardware verification test because it is available as a digital I/O pin on the ESP32 and is not used by the firmware for another purpose.

The firmware configures GPIO18 with:

```c
.mode = GPIO_MODE_INPUT_OUTPUT,
.pull_up_en = GPIO_PULLUP_DISABLE,
.pull_down_en = GPIO_PULLDOWN_DISABLE,
.intr_type = GPIO_INTR_DISABLE,
```

The input/output mode enables both:

- `gpio_set_level()` to drive the output.
- `gpio_get_level()` to read back the current logic level.

The firmware starts GPIO18 LOW. It then waits approximately one second, sets HIGH, waits approximately one second, sets LOW, and repeats.

The complete LOW-HIGH-LOW cycle takes approximately two seconds. It is not a 1 Hz square wave.

## GPIO Electrical Characteristics for Testing

GPIO18 is a digital ESP32 GPIO in the 3.3 V logic domain. The firmware does not enable internal pull-up or pull-down resistors and does not configure an interrupt.

The verification procedure is limited to firmware-controlled state readback and serial log observation. No independent multimeter measurement of GPIO18 voltage was recorded.

For future electrical testing:

- Use a suitable instrument or logic analyzer.
- Avoid applying voltages outside the ESP32 GPIO specification.
- Avoid excessive load on the pin.
- Keep the test setup electrically isolated from unrelated board functions.

No claim of independent voltage verification is made in this document.

## Hardware Verification Procedure

1. Connect the board to the host using the USB data cable.
2. Confirm that the Silicon Labs CP2102 USB serial device is present.
3. Build and upload the Phase 1 firmware.
4. Open a serial monitor at 115200 baud.
5. Reset or power-cycle the board.
6. Confirm the ESP32-D0WD-V3 identification and revision.
7. Confirm the two-core CPU report.
8. Confirm the 4 MB physical flash report.
9. Confirm the GPIO18 initial LOW state.
10. Observe alternating HIGH and LOW serial readback messages.
11. Confirm that the state changes occur at approximately one-second intervals.

The verification establishes chip, flash, firmware, serial, and GPIO state behavior. It does not establish independent electrical voltage measurements or side-channel measurements.
