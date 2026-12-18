#!/usr/bin/env bash

set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(git -C "$SCRIPT_DIR" rev-parse --show-toplevel 2>/dev/null || true)"

if [[ -z "$REPO_ROOT" ]]; then
    printf 'ERROR: repository root was not found from %s\n' "$SCRIPT_DIR" >&2
    exit 1
fi

cd "$REPO_ROOT"

print_section() {
    printf '\n== %s ==\n' "$1"
}

print_unavailable() {
    printf '%s: unavailable\n' "$1"
}

PIO_BIN=""
if command -v pio >/dev/null 2>&1; then
    PIO_BIN="$(command -v pio)"
elif command -v platformio >/dev/null 2>&1; then
    PIO_BIN="$(command -v platformio)"
elif [[ -x "$HOME/.venvs/esp32-mlkem/bin/pio" ]]; then
    PIO_BIN="$HOME/.venvs/esp32-mlkem/bin/pio"
fi

print_section "Run identity"
printf 'Timestamp: %s\n' "$(date --iso-8601=seconds)"
REMOTE_URL="$(git remote get-url origin 2>/dev/null || true)"
if [[ -n "$REMOTE_URL" ]]; then
    REPO_NAME="$(basename "$REMOTE_URL" .git)"
else
    REPO_NAME="$(basename "$REPO_ROOT")"
fi
printf 'Repository: %s\n' "$REPO_NAME"
BRANCH="$(git branch --show-current)"
if [[ -n "$BRANCH" ]]; then
    printf 'Branch: %s\n' "$BRANCH"
else
    printf 'Branch: detached HEAD\n'
fi
printf 'HEAD: %s\n' "$(git rev-parse HEAD)"

STATUS="$(git status --porcelain)"
if [[ -n "$STATUS" ]]; then
    printf 'Working tree: DIRTY\n'
    printf '%s\n' \
        "WARNING: HEAD alone does not fully identify the firmware source used for a build."
else
    printf 'Working tree: CLEAN\n'
fi

print_section "Git reproducibility summary"
if git diff --stat --no-ext-diff | grep -q .; then
    git diff --stat --no-ext-diff
else
    printf 'Tracked unstaged changes: none\n'
fi
if git diff --cached --stat --no-ext-diff | grep -q .; then
    git diff --cached --stat --no-ext-diff
else
    printf 'Tracked staged changes: none\n'
fi

UNTRACKED="$(git ls-files --others --exclude-standard)"
if [[ -n "$UNTRACKED" ]]; then
    printf 'Untracked files:\n%s\n' "$UNTRACKED"
else
    printf 'Untracked files: none\n'
fi

print_section "Toolchain"
if [[ -n "$PIO_BIN" ]]; then
    printf 'PlatformIO executable: %s\n' "$PIO_BIN"
    "$PIO_BIN" --version || print_unavailable "PlatformIO Core version"

    printf '\nPlatformIO package list: esp32dev\n'
    "$PIO_BIN" pkg list -e esp32dev 2>&1 || \
        print_unavailable "esp32dev package list"

    printf '\nPlatformIO package list: esp32dev_sca\n'
    "$PIO_BIN" pkg list -e esp32dev_sca 2>&1 || \
        print_unavailable "esp32dev_sca package list"

    PLATFORM_LIST="$("$PIO_BIN" pkg list -e esp32dev 2>&1 || true)"
    PLATFORM_VERSION="$(printf '%s\n' "$PLATFORM_LIST" |
        sed -n 's/^Platform espressif32 @ \([^ ]*\).*/\1/p' |
        head -n 1)"
    if [[ -n "$PLATFORM_VERSION" ]]; then
        printf '\nEspressif32 platform version: %s\n' "$PLATFORM_VERSION"
    else
        print_unavailable "Espressif32 platform version"
    fi
else
    print_unavailable "PlatformIO executable"
fi

XTENSA_GCC="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32-elf-gcc"
if [[ -x "$XTENSA_GCC" ]]; then
    "$XTENSA_GCC" --version | head -n 1
else
    print_unavailable "Xtensa ESP32 GCC compiler"
fi

ESP_IDF_VERSION_FILE="$HOME/.platformio/packages/framework-espidf/version.txt"
if [[ -r "$ESP_IDF_VERSION_FILE" ]]; then
    printf 'ESP-IDF framework version: %s\n' \
        "$(head -n 1 "$ESP_IDF_VERSION_FILE")"
else
    print_unavailable "ESP-IDF framework version"
fi

print_section "Build configuration"
for SDKCONFIG in sdkconfig.esp32dev sdkconfig.esp32dev_sca; do
    printf '\n%s\n' "$SDKCONFIG"
    if [[ -r "$SDKCONFIG" ]]; then
        grep -E \
            'CONFIG_(ESPTOOLPY_FLASHSIZE=|ESP_DEFAULT_CPU_FREQ_MHZ=|FREERTOS_HZ=|FREERTOS_UNICORE|FREERTOS_SMP)' \
            "$SDKCONFIG" || print_unavailable "relevant SDK configuration"
    else
        print_unavailable "$SDKCONFIG"
    fi
done

printf '\nSCA task core affinity (source):\n'
grep -n 'SCA_MEASUREMENT_TASK_CORE' \
    components/mlkem_test/mlkem_test.c || \
    print_unavailable "SCA task core affinity"

print_section "Reproduction commands"
cat <<'EOF'
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev_sca
~/.venvs/esp32-mlkem/bin/pio run -e esp32dev_sca -t upload
~/.venvs/esp32-mlkem/bin/pio device monitor -e esp32dev_sca
EOF
