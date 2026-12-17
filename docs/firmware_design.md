# Firmware Design

## Overview

The Phase 1 firmware is a single C application in `src/main.c`. It uses ESP-IDF APIs and FreeRTOS delay functions through PlatformIO's ESP-IDF framework.

The application performs hardware identification, heap and flash reporting, GPIO initialization, GPIO state switching, and GPIO readback. It does not integrate ML-KEM-768 or side-channel instrumentation.

## Application Entry Point

The ESP-IDF application entry point is:

```c
void app_main(void)
```

ESP-IDF calls `app_main()` after system initialization. The function:

1. Logs a startup message.
2. Reads chip information.
3. Reports heap values.
4. Reports physical flash capacity.
5. Configures GPIO18.
6. Starts GPIO18 LOW.
7. Runs a continuous HIGH/LOW toggle loop.

## Chip Identification

The firmware declares an `esp_chip_info_t` structure and calls:

```c
esp_chip_info(&chip_info);
```

The structure supplies:

- `model`
- `revision`
- `cores`

The `chip_model_name()` helper maps `CHIP_ESP32` to `"ESP32"` and returns `"Unknown"` for an unrecognized model.

The firmware logs:

- Chip model.
- Chip revision.
- Number of CPU cores.

The recorded runtime result was:

```text
Chip model: ESP32
Chip revision: 301
CPU cores: 2
```

The value `301` is the ESP-IDF integer representation of silicon revision 3.1.

## Heap Reporting

The firmware calls:

```c
esp_get_free_heap_size()
esp_get_minimum_free_heap_size()
```

The first function reports the currently available free heap. The second reports the minimum free heap observed since the relevant ESP-IDF heap tracking began.

The recorded test run reported:

```text
Available free heap: 305284 bytes
Minimum free heap: 305284 bytes
```

These values are observations from that run. They are not guaranteed to be identical for every boot or execution.

## Flash Capacity Reporting

The firmware checks `esp_flash_default_chip` and, when available, calls:

```c
esp_flash_get_physical_size(esp_flash_default_chip, &flash_size)
```

The returned value is the physical SPI flash capacity in bytes. The recorded run reported:

```text
Flash capacity: 4194304 bytes
```

This is 4 MB. The firmware's flash reporting is independent of the factory application partition size.

If the default flash chip handle is unavailable, the firmware logs an error. If the physical-size call fails, it logs the ESP-IDF error name.

## GPIO Initialization

GPIO18 is configured through `gpio_config()`:

```c
gpio_config_t gpio_cfg = {
    .pin_bit_mask = (1ULL << GPIO_OUTPUT_PIN),
    .mode = GPIO_MODE_INPUT_OUTPUT,
    .pull_up_en = GPIO_PULLUP_DISABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
};
```

The configuration:

- Selects GPIO18 using a pin bit mask.
- Enables input and output mode.
- Disables internal pull-up.
- Disables internal pull-down.
- Disables interrupts.

If `gpio_config()` returns an error, `app_main()` logs the error and returns.

## GPIO_MODE_INPUT_OUTPUT

`GPIO_MODE_INPUT_OUTPUT` is used because the application must both drive GPIO18 and read the resulting logic level.

The output function is:

```c
gpio_set_level()
```

The readback function is:

```c
gpio_get_level()
```

Using output-only mode would not provide the input readback required by this firmware. Input/output mode allows the application to verify the level that is currently present on GPIO18.

## GPIO State-Setting Function

The static helper `set_gpio_state()` accepts a logic level:

```c
static esp_err_t set_gpio_state(uint32_t level)
```

It:

1. Calls `gpio_set_level(GPIO_OUTPUT_PIN, level)`.
2. Returns the error if the output operation fails.
3. Logs the ESP-IDF error name.
4. Calls `gpio_get_level(GPIO_OUTPUT_PIN)` after a successful write.
5. Logs `"HIGH"` or `"LOW"` based on the readback.
6. Returns `ESP_OK`.

The helper therefore provides both operation error handling and observable state readback.

## GPIO Toggle Sequence

After GPIO configuration, the firmware calls `set_gpio_state(0)` to start GPIO18 LOW.

The infinite loop then performs:

```c
vTaskDelay(pdMS_TO_TICKS(GPIO_TOGGLE_INTERVAL_MS));
set_gpio_state(1);

vTaskDelay(pdMS_TO_TICKS(GPIO_TOGGLE_INTERVAL_MS));
set_gpio_state(0);
```

The state interval is approximately one second. The complete LOW-HIGH-LOW cycle is approximately two seconds, not a 1 Hz square wave.

The loop is intentionally simple and does not allocate memory or perform busy-waiting.

## FreeRTOS Delay Mechanism

The firmware includes FreeRTOS task APIs and uses:

```c
vTaskDelay(pdMS_TO_TICKS(GPIO_TOGGLE_INTERVAL_MS))
```

`pdMS_TO_TICKS()` converts the 1000 ms interval to FreeRTOS ticks. `vTaskDelay()` blocks the current task for that interval, allowing the scheduler to run other tasks.

The delay is a scheduler-aware blocking delay rather than a busy-wait loop.

## Error Handling

The firmware handles errors from:

- `gpio_config()`
- `gpio_set_level()`
- `esp_flash_get_physical_size()`

The `gpio_config()` failure path logs an error and returns from `app_main()`.

The initial `set_gpio_state(0)` failure path returns from `app_main()` without continuing the test.

Inside the toggle loop:

- A HIGH output failure logs `"Stopping GPIO test after output failure"` and returns.
- A LOW output failure logs the same message and returns.

This fail-stop behavior prevents the firmware from continuing the GPIO test after an output operation fails.

## Serial Logging

The firmware uses:

```c
ESP_LOGI()
ESP_LOGE()
```

`ESP_LOGI()` reports normal startup, hardware, heap, flash, and GPIO state information. `ESP_LOGE()` reports errors.

The log tag is:

```c
#define TAG "phase1"
```

The serial monitor is configured for 115200 baud.

## API Summary

| API | Purpose |
| --- | --- |
| `esp_chip_info()` | Read chip model, revision, and core count |
| `esp_get_free_heap_size()` | Read current free heap |
| `esp_get_minimum_free_heap_size()` | Read minimum observed free heap |
| `esp_flash_get_physical_size()` | Read physical flash capacity |
| `gpio_config()` | Configure GPIO18 mode and electrical options |
| `gpio_set_level()` | Set GPIO18 HIGH or LOW |
| `gpio_get_level()` | Read GPIO18's current logic level |
| `vTaskDelay()` | Block for a FreeRTOS tick interval |
| `pdMS_TO_TICKS()` | Convert milliseconds to FreeRTOS ticks |
| `ESP_LOGI()` | Log normal information |
| `ESP_LOGE()` | Log errors |
