#!/usr/bin/env bash
set -euo pipefail

PLATFORM="${1:-pico}"
BUILD_TYPE="${2:-Debug}"

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$PROJECT_ROOT/build/$PLATFORM"

mkdir -p "$BUILD_DIR"

case "$PLATFORM" in
pico)
  echo "==> Configuring for Pico..."
  cmake -B "$BUILD_DIR" "$PROJECT_ROOT" \
    -DPLATFORM=pico \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DPICO_BOARD=pico \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  echo "==> Building..."
  cmake --build "$BUILD_DIR" -j"$(nproc)"
  echo "==> Done. UF2 is at: $BUILD_DIR/*.uf2"
  ;;
sim)
  echo "==> Configuring for Sim..."
  cmake -B "$BUILD_DIR" "$PROJECT_ROOT" \
    -DPLATFORM=sim \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  echo "==> Building..."
  cmake --build "$BUILD_DIR" -j"$(nproc)"
  echo "==> Done. Binary at: $BUILD_DIR/sim"
  ;;
*)
  echo "Usage: $0 [pico|sim]" >&2
  exit 1
  ;;
esac

# Merge compile_commands.json
PICO_CC="$PROJECT_ROOT/build/pico/compile_commands.json"
SIM_CC="$PROJECT_ROOT/build/sim/compile_commands.json"

if [[ -f "$PICO_CC" && -f "$SIM_CC" ]]; then
  echo "==> Merging compile_commands.json..."
  jq -s 'add' "$PICO_CC" "$SIM_CC" >"$PROJECT_ROOT/compile_commands.json"
elif [[ -f "$BUILD_DIR/compile_commands.json" ]]; then
  cp "$BUILD_DIR/compile_commands.json" "$PROJECT_ROOT/compile_commands.json"
fi
