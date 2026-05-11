#!/usr/bin/env bash
set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$PROJECT_ROOT/build/pico"

echo "==> Cleaning build directory..."
rm -rf "$BUILD_DIR"

echo "==> Configuring..."
cmake -B "$BUILD_DIR" "$PROJECT_ROOT" \
  -DPLATFORM=pico \
  -DPICO_BOARD=pico \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

echo "==> Building..."
cmake --build "$BUILD_DIR" -j"$(nproc)"

echo "==> Done. UF2 is at: $BUILD_DIR/*.uf2"
