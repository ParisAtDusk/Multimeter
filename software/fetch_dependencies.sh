#!/usr/bin/env bash
set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$PROJECT_ROOT/build"
TOOLCHAIN_DIR="$PROJECT_ROOT/toolchain"
PICO_SDK_DIR="$TOOLCHAIN_DIR/pico-sdk"
FREERTOS_DIR="$TOOLCHAIN_DIR/freertos-kernel"

if [ ! -f "$PICO_SDK_DIR/pico_sdk_init.cmake" ]; then
  echo "==> Fetching Pico SDK..."
  mkdir -p "$TOOLCHAIN_DIR"
  git clone --branch 2.2.0 --depth 1 \
    https://github.com/raspberrypi/pico-sdk.git \
    "$PICO_SDK_DIR"
  git -C "$PICO_SDK_DIR" submodule update --init --recursive
fi

if [ ! -f "$FREERTOS_DIR/CMakeLists.txt" ]; then
  echo "==> Fetching FreeRTOS Kernel..."
  mkdir -p "$TOOLCHAIN_DIR"
  git clone --branch V11.3.0 --depth 1 \
    https://github.com/FreeRTOS/FreeRTOS-Kernel.git \
    "$FREERTOS_DIR"
fi

echo "==> Done."
