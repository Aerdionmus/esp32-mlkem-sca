# ESP32 ML-KEM-768 Side-Channel Analysis

## Project Overview

This repository contains ESP32 firmware for ML-KEM-768 correctness
validation and controlled decapsulation acquisition preparation.

The project uses:

- PlatformIO with ESP-IDF 5.4.0.
- The pinned mlkem-native ML-KEM-768 implementation.
- ESP-IDF hardware entropy through Mbed TLS CTR-DRBG.
- A task-owned RNG lifecycle with non-owner request rejection.
- Deterministic ACVP validation and randomized KEM tests.
- A separate SCA firmware environment for fixed-input decapsulation
  acquisition.

The project is an experimental firmware and research platform. It does not
claim NIST certification, constant-time behavior, side-channel leakage,
vulnerability, TVLA, CPA, or key recovery.

## Current Status

The repository currently provides:

- Stage 3 deterministic ML-KEM-768 ACVP validation.
- Stage 4 randomized key generation.
- Stage 5 randomized encapsulation and decapsulation.
- Stage 6 integrated randomized key generation, encapsulation, and
  decapsulation.
- Stage 7 SCA decapsulation acquisition firmware.
- Task-owned CTR-DRBG RNG protection.
- A host-side run-metadata capture script.

The normal `esp32dev` environment preserves the validation workflow. The
`esp32dev_sca` environment starts only the SCA measurement task and bypasses
the normal validation tasks and periodic GPIO diagnostics.

No physical power traces have been captured or analysed as part of the
current firmware validation.

## Cryptographic and RNG Architecture

The ML-KEM-768 implementation is supplied by the pinned mlkem-native
dependency in `components/mlkem_native/`. The repository uses the existing
NIST FIPS 203 ML-KEM-768 API and preserves the pinned configuration.

The `platform_rng` component uses:

- ESP-IDF hardware entropy.
- Mbed TLS CTR-DRBG.
- AES-256 CTR-DRBG configuration.
- The existing personalization and reseed interval.
- The existing `randombytes()` integration.

The task which successfully initializes the RNG becomes its owner.
Random-byte requests and deinitialization are accepted only from that task.

## SCA Acquisition Firmware

The SCA environment executes fixed-input ML-KEM-768 decapsulation using:

- `acvp_decap_sk`
- `acvp_decap_ct`
- `acvp_decap_ss`

The task:

- Performs configurable untriggered warm-up decapsulations.
- Waits for a configurable oscilloscope arming delay.
- Executes configurable measured decapsulation traces.
- Drives the configured trigger GPIO HIGH immediately before
  decapsulation and LOW immediately after the API returns.
- Records software decapsulation duration with `esp_timer_get_time()`.
- Verifies each returned shared secret.
- Zeroizes temporary shared-secret buffers.

The firmware reports a software-measured elapsed interval. It does not
calculate or claim an oscilloscope-measured electrical pulse width.

Default SCA parameters:

| Parameter | Default |
| --- | --- |
| Warm-up count | 1 |
| Measured trace count | 10 |
| Arm delay | 5000 ms |
| Inter-trace delay | 250 ms |
| Trigger GPIO | GPIO18 |
| Task stack | 32768 bytes |
| Task priority | 5 |
| Task core affinity | Core 1 |

See [SCA acquisition documentation](docs/sca_acquisition.md) for the
experimental design, timing methodology, scheduling configuration, build
procedure, validation procedure, and limitations.

## Build Instructions

Build the normal validation firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev
```

Build the SCA firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev_sca
```

The repository uses PlatformIO environments configured in `platformio.ini`.
The normal environment remains the validation firmware. The SCA environment
adds `-DSCA_MEASUREMENT_MODE=1`.

## Upload and Serial Monitoring

Upload the normal validation firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev -t upload
```

Upload the SCA firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev_sca -t upload
```

Monitor the SCA firmware:

```sh
~/.venvs/esp32-mlkem/bin/pio device monitor -e esp32dev_sca
```

The current project configuration uses `/dev/ttyUSB0`. Update the PlatformIO
port settings when the host serial device differs.

## Run Metadata Capture

From the repository root:

```sh
scripts/capture_sca_run_metadata.sh
```

The script records:

- Timestamp and repository identity.
- Git branch, HEAD commit, working-tree status, and diff summary.
- PlatformIO Core and Espressif32 platform versions.
- Installed packages for both environments.
- Xtensa GCC compiler version.
- ESP-IDF framework version.
- Relevant SDK configuration values.
- Reproduction commands.

For a dirty working tree, the HEAD commit alone does not fully identify the
firmware source used for a build.

## Repository Structure

```text
esp32-mlkem-sca/
├── README.md
├── platformio.ini
├── sdkconfig.esp32dev
├── sdkconfig.esp32dev_sca
├── components/
│   ├── mlkem_native/
│   ├── mlkem_test/
│   └── platform_rng/
├── docs/
│   ├── development_environment.md
│   ├── firmware_design.md
│   ├── hardware.md
│   ├── test_report.md
│   └── sca_acquisition.md
├── scripts/
│   └── capture_sca_run_metadata.sh
├── src/
└── logs/
```

## Historical Phase 1 Validation

The Phase 1 hardware and firmware verification established:

- ESP32-D0WD-V3 identification.
- Two CPU cores.
- 4 MB physical flash.
- ESP-IDF firmware compilation and upload.
- Serial communication at 115200 baud.
- GPIO18 initialization and state switching.

Historical details remain in:

- [Hardware](docs/hardware.md)
- [Firmware design](docs/firmware_design.md)
- [Phase 1 test report](docs/test_report.md)
- [Development environment](docs/development_environment.md)

The historical Phase 1 work did not include ML-KEM-768 or side-channel
measurement.

## Known Limitations

- No physical power trace acquisition or analysis has been performed.
- The SCA firmware does not establish side-channel leakage or vulnerability.
- Software timing is an elapsed interval with timer API overhead.
- The actual electrical GPIO pulse width requires external instrumentation.
- Core affinity does not guarantee perfect CPU isolation.
- The current firmware does not claim NIST certification or constant-time
  behavior.
- The serial port can differ between host systems.

## Project Maturity

The repository is a reproducible experimental firmware project with
validated cryptographic test workflows and an SCA acquisition environment.
It is not yet a completed side-channel analysis study.
