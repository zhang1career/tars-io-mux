#!/usr/bin/env bash
# Build (if needed) and flash tars-io-mux.elf via OpenOCD + CMSIS-DAP.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build/Release}"
ELF="$BUILD_DIR/tars-io-mux.elf"
CFG="$ROOT/openocd.cfg"
BOARD_ID="${BOARD_ID:-0}"
IOMUX_HW_V01A="${IOMUX_HW_V01A:-OFF}"

CMAKE_BIN="${CMAKE_BIN:-}"
if [[ -z "$CMAKE_BIN" ]]; then
  if command -v cmake >/dev/null 2>&1; then
    CMAKE_BIN="$(command -v cmake)"
  elif [[ -x /Applications/CMake.app/Contents/bin/cmake ]]; then
    CMAKE_BIN=/Applications/CMake.app/Contents/bin/cmake
  elif [[ -x /Applications/CLion.app/Contents/bin/cmake/mac/x64/bin/cmake ]]; then
    CMAKE_BIN=/Applications/CLion.app/Contents/bin/cmake/mac/x64/bin/cmake
  else
    echo "cmake not found; set CMAKE_BIN=..." >&2
    exit 1
  fi
fi

if [[ ! -f "$BUILD_DIR/build.ninja" && ! -f "$BUILD_DIR/Makefile" ]]; then
  echo "==> configure Release (BOARD_ID=${BOARD_ID}, IOMUX_HW_V01A=${IOMUX_HW_V01A})"
  "$CMAKE_BIN" -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DBOARD_ID="$BOARD_ID" \
    -DIOMUX_HW_V01A="$IOMUX_HW_V01A"
fi

echo "==> build"
"$CMAKE_BIN" --build "$BUILD_DIR"

if [[ ! -f "$ELF" ]]; then
  echo "missing ELF: $ELF" >&2
  exit 1
fi

echo "==> flash $ELF"
openocd -f "$CFG" -c "program $ELF verify reset exit"

echo "==> done"
