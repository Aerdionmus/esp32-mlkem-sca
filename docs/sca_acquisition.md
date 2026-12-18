# ML-KEM-768 Decapsulation Acquisition

## Project purpose

This document describes the ESP32 firmware used to acquire repeatable
ML-KEM-768 decapsulation measurements. The firmware is a controlled
experimental platform for a fixed-input deterministic decapsulation
operation. It is not a production cryptographic implementation or a
side-channel analysis result.

The project uses the pinned mlkem-native ML-KEM-768 implementation,
ESP-IDF 5.4.0, and the ESP32 Xtensa development environment. The current
firmware prepares acquisition windows but does not claim that power traces
have been captured or analysed.

## Experimental design

The SCA environment uses the fixed ACVP decapsulation vectors:

- `acvp_decap_sk`
- `acvp_decap_ct`
- `acvp_decap_ss`

The secret key and ciphertext are fixed for every warm-up and measured
operation. The firmware does not generate a new keypair or perform
randomized encapsulation.

Before acquisition, the task performs a configurable number of
untriggered decapsulation warm-up operations. Each warm-up:

1. Uses `acvp_decap_ct` and `acvp_decap_sk`.
2. Compares the output against `acvp_decap_ss`.
3. Runs while the trigger GPIO is LOW.
4. Is zeroized with `mbedtls_platform_zeroize()`.
5. Stops the measurement safely on failure.

Warm-up operations are excluded from trace counts and timing statistics.

After the warm-up, the firmware waits for the configured arming delay.
It then performs the configured number of measured decapsulation operations.
The inter-trace delay is applied between successful measured operations.

For each measured operation:

1. The shared-secret buffer is zeroized.
2. The configured trigger GPIO is driven HIGH.
3. `ESP32_MLKEM_NATIVE_MLKEM768_dec()` is called.
4. The trigger GPIO is driven LOW immediately after the API returns.
5. The decapsulation return value is checked.
6. The shared secret is compared with `acvp_decap_ss`.
7. Serial logging and statistics aggregation occur outside the trigger
   interval.

The trigger GPIO is driven LOW during warm-up, between acquisitions, and
during cleanup.

## Timing methodology

The firmware records three distinct concepts:

1. **Software decapsulation duration**

   `esp_timer_get_time()` is called immediately before and after the
   decapsulation API call. The difference is reported in microseconds.
   This is a software-measured elapsed interval around the API call. It
   includes finite timestamp API overhead and has 1-microsecond timing
   accuracy. It is not an exact count of CPU execution cycles spent
   exclusively inside the function.

2. **Electrical trigger GPIO pulse**

   The physical GPIO HIGH-to-LOW pulse includes the GPIO driver calls and
   their overhead. The firmware does not calculate or claim an
   oscilloscope-measured pulse width.

3. **External power trace duration**

   The duration of a physical power trace is measured by external
   instrumentation. It is separate from the software timer and the GPIO
   pulse measurement.

The software timer does not independently establish the physical GPIO
pulse width or the duration of an external power trace.

## Scheduling configuration

The SCA measurement task is configured in `mlkem_test.c` as:

| Setting | Value |
| --- | --- |
| Stack size | 32768 bytes |
| Task priority | 5 |
| Task core affinity | Core 1 |
| FreeRTOS tick rate | 100 Hz |
| CPU frequency | 160 MHz |

The task reports the actual executing core and task priority at runtime.
The configured core is also logged. The ESP32 build uses dual-core
FreeRTOS configuration; `CONFIG_FREERTOS_UNICORE` is not set.

Other system activity, interrupts, scheduler behavior, cache effects,
and GPIO driver work can influence execution. The core affinity does not
provide perfect CPU isolation.

## Acquisition parameters

The source defines these compile-time parameters:

| Macro | Default | Meaning |
| --- | --- | --- |
| `SCA_WARMUP_COUNT` | 1 | Number of untriggered warm-up decapsulations |
| `SCA_TRACE_COUNT` | 10 | Number of requested measured traces |
| `SCA_ARM_DELAY_MS` | 5000 | Delay before the first measured trace |
| `SCA_INTER_TRACE_DELAY_MS` | 250 | Delay between measured traces |
| `SCA_TRIGGER_GPIO` | `GPIO_NUM_18` | Trigger GPIO |

`SCA_TRACE_COUNT` must be at least 1. `SCA_WARMUP_COUNT` must not be
negative.

The parameters can be overridden through PlatformIO `build_flags`, for
example:

```ini
[env:esp32dev_sca]
extends = env:esp32dev
build_flags =
    -DSCA_MEASUREMENT_MODE=1
    -DSCA_WARMUP_COUNT=3
    -DSCA_TRACE_COUNT=20
    -DSCA_ARM_DELAY_MS=5000
    -DSCA_INTER_TRACE_DELAY_MS=250
    -DSCA_TRIGGER_GPIO=GPIO_NUM_18
```

The source also defaults `SCA_MEASUREMENT_MODE` to 0. The `esp32dev_sca`
environment enables measurement mode with `-DSCA_MEASUREMENT_MODE=1`.

## Build and flash procedure

Build the normal validation firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev
```

Build the SCA firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev_sca
```

Upload the SCA firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev_sca -t upload
```

Open the serial monitor:

```sh
~/.venvs/esp32-mlkem/bin/pio device monitor -e esp32dev_sca
```

Capture the serial output with the host terminal or logging utility. The
firmware reports the startup configuration, warm-up result, each measured
trace result, timing statistics, and final PASS/FAIL result.

Capture run metadata before or after acquisition:

```sh
scripts/capture_sca_run_metadata.sh
```

The metadata script detects the repository root and reports Git identity,
working-tree status, PlatformIO package versions, compiler/framework
versions, SDK configuration, and reproduction commands.

## Validation procedure

Verify the following serial results:

- The SCA measurement mode is active.
- The expected target operation, trigger GPIO, warm-up count, trace count,
  arm delay, and inter-trace delay are logged.
- Every warm-up reports `SCA warm-up decapsulation: PASS`.
- Each measured decapsulation reports a zero return status.
- Each shared-secret comparison reports PASS.
- Successful trace count equals the requested trace count.
- Failed trace count is zero.
- Minimum, maximum, and average software decapsulation durations are
  reported.
- The overall measurement result is PASS.

If any warm-up or measured operation fails, the task stops subsequent
captures and drives the trigger GPIO LOW.

## Reproducibility and limitations

Record:

- Git branch and HEAD commit.
- Working-tree status and concise diff summary.
- PlatformIO Core, Espressif32 platform, ESP-IDF, and compiler versions.
- SDK configuration values.
- Hardware board and USB/UART interface.
- External oscilloscope or logic-analyzer configuration.

The metadata script identifies whether the working tree is clean or dirty.
For a dirty working tree, the HEAD commit alone does not fully identify the
firmware source used for a build.

The current firmware validation has not captured or analysed physical power
traces. An oscilloscope or logic analyzer is required to inspect the actual
GPIO waveform and to measure physical pulse width.

The current work does not establish side-channel leakage, vulnerability,
TVLA, CPA, or key recovery. No such claim is made.
