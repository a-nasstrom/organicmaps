#!/usr/bin/env bash
# Draws data/symbols_watch, the map symbols of the watch apps: see data/styles/watch_icons/README.md.
set -euo pipefail

export PYTHONDONTWRITEBYTECODE=1

OMIM_PATH="${OMIM_PATH:-$(cd "$(dirname "$0")/../.."; pwd)}"
BUILD_DIR="$OMIM_PATH/build"
SKIN_GENERATOR="${SKIN_GENERATOR:-}"

if [ -z "$SKIN_GENERATOR" ]; then
  cmake -S "$OMIM_PATH" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
  cmake --build "$BUILD_DIR" --target skin_generator_tool
  SKIN_GENERATOR="$BUILD_DIR/skin_generator_tool"
fi

QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" \
  python3 "$OMIM_PATH/tools/python/watch_symbols.py" "$OMIM_PATH/data" "$SKIN_GENERATOR"
