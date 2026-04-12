#!/usr/bin/env bash
set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$PROJECT_ROOT/build"

echo "==> Cleaning build directory..."
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

echo "==> Configuring..."
cmake .. \
  -DPICO_BOARD=pico \
  -DPICO_SDK_FETCH_FROM_GIT=OFF \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON

echo "==> Building..."
make -j"$(nproc)"

echo "==> Done. UF2 is at: $BUILD_DIR/led_matrix_counter.uf2"
