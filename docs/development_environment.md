# Development Environment

## Host Environment

The development environment is Ubuntu Linux running Visual Studio Code.

The project uses:

- PlatformIO IDE extension for VS Code.
- PlatformIO Core 6.2.0.
- PlatformIO Espressif32 platform 6.10.0.
- ESP-IDF 5.4.0.
- Xtensa ESP32 GCC toolchain 14.2.0+20241119.
- esptool 4.5.1.

PlatformIO supplies the ESP-IDF framework and Xtensa toolchain for the `esp32dev` environment.

## Visual Studio Code and PlatformIO

The repository includes a VS Code recommendation for the PlatformIO IDE extension:

```text
.vscode/extensions.json
```

The recommended extension is `platformio.platformio-ide`.

The PlatformIO IDE extension uses PlatformIO Core to build, upload, and monitor the project.

## PlatformIO Project Configuration

The `platformio.ini` environment is:

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = espidf

monitor_speed = 115200
monitor_port = /dev/ttyUSB0

upload_port = /dev/ttyUSB0
```

The project uses:

- PlatformIO environment: `esp32dev`.
- Board definition: `esp32dev`.
- Framework: ESP-IDF.
- Monitor speed: 115200 baud.
- Current upload port: `/dev/ttyUSB0`.
- Current monitor port: `/dev/ttyUSB0`.

The current serial port is specific to the development machine. On another system, inspect the available USB serial devices and change `upload_port` and `monitor_port` as needed.

## USB Serial Configuration

The verified USB-to-UART bridge is a Silicon Labs CP2102. The host serial interface is USB.

The tested Ubuntu environment automatically recognised the CP2102 bridge through the Linux kernel driver. No separate CP2102 driver installation was required.

On the current development machine:

```text
/dev/ttyUSB0
```

On another Linux system, the device can have a different name, such as `/dev/ttyUSB1` or another USB serial identifier. Users can identify the device by checking kernel messages, for example with `dmesg | grep -i cp210x`, and listing available USB serial devices with `ls -l /dev/ttyUSB*`.

Use the host's serial-device list to identify the correct port before upload or monitoring.

## ESP-IDF Configuration

The project uses ESP-IDF 5.4.0. The project-specific SDK configuration is stored in:

```text
sdkconfig.esp32dev
```

The physical flash configuration is:

```text
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHSIZE="4MB"
```

The serial monitor baud is also configured as 115200.

## Build Command

From the repository root:

```sh
~/.platformio/penv/bin/pio run -e esp32dev
```

This command:

- Loads the `esp32dev` environment.
- Uses ESP-IDF 5.4.0 through PlatformIO.
- Compiles the C firmware.
- Links the firmware image.
- Produces the PlatformIO build outputs.

The command is intentionally written with the PlatformIO Core executable path used by the current environment. Do not hardcode a personal username or machine-specific absolute path in repository documentation.

## Upload Command

With the board connected through USB:

```sh
~/.platformio/penv/bin/pio run -e esp32dev -t upload
```

This command builds when required and uploads the firmware using the configured `upload_port`.

The current project configuration uses `/dev/ttyUSB0`. If the device name differs, update `upload_port` in `platformio.ini` or provide the applicable PlatformIO port selection for the system.

## Serial Monitor Command

```sh
~/.platformio/penv/bin/pio device monitor -e esp32dev
```

This command opens the PlatformIO serial monitor using the `esp32dev` environment. The configured monitor speed is 115200 baud.

The current monitor port is `/dev/ttyUSB0`. Use the correct host serial device if it differs.

## Reproducibility Checklist

Before building:

1. Confirm that PlatformIO Core is installed.
2. Confirm that the Espressif32 platform is installed.
3. Confirm that ESP-IDF 5.4.0 is selected by the project.
4. Confirm that the board is connected.
5. Confirm the USB serial device name.
6. Confirm `platformio.ini` has the applicable upload and monitor ports.

Before uploading:

1. Close any other application that is using the serial port.
2. Confirm the board is powered through USB.
3. Confirm the correct serial device is selected.

After upload:

1. Open the serial monitor at 115200 baud.
2. Reset or power-cycle the board.
3. Confirm the startup and hardware information messages.
4. Confirm GPIO18 HIGH/LOW readback.
