#!/usr/bin/env bash
# Draws data/symbols_watch, the map symbols of the watch apps: see data/styles/map_icons/README.md.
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

# Of libs/wearable/list_icons.cpp.
LISTS=(
  alpine_hut atm bank bar bus caravan_site drinking-water fuel hospital hotel parking peak pharmacy
  playground police postbox recycling remains restaurant second_hand_shop shelter shop shop-bicycle supermarket theatre toilets
  viewpoint wifi
)

QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" \
  python3 "$OMIM_PATH/tools/python/map_icons.py" "$OMIM_PATH/data" "$SKIN_GENERATOR" "$OMIM_PATH/data/symbols_watch" \
    --looks light dark neon roadster --pixels 36 --extra route-point-finish --styles \
    "default/include/*.mapcss" "outdoors/include/*.mapcss" "outdoors/watch_*/*.mapcss" \
    "outdoors/neon/*.mapcss" "outdoors/roadster/*.mapcss" \
    --lists "${LISTS[@]}"
