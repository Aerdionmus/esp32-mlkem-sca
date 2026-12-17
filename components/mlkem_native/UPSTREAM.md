# Upstream Project Information

Project: mlkem-native
Version: v2.1.0

Upstream repository:
https://github.com/pq-code-package/mlkem-native

Pinned upstream commit:
4d69d6b0358e678e3a694ea1bb8404a41770f68e

## Local Integration

This directory contains the upstream mlkem-native source integrated
as an ESP-IDF component for the ESP32 ML-KEM-768 project.

Project-specific configuration:
- mlkem/mlkem_native_config.h

Build integration:
- mlkem/mlkem_native.c is compiled as the component source.
- mlkem/mlkem_native_asm.S is retained but not compiled.

The configuration provides the ESP32-specific namespace,
ML-KEM-768 parameter set, and capability-aware memory allocation.

## Licensing

The upstream LICENSE file is preserved in this directory.
Individual upstream source files retain their original
copyright and licensing notices.
