#!/usr/bin/env bash
# Builds watch_core_bench for watchOS and runs it in a watch simulator when building for the simulator.
#
# Usage: build_and_run.sh [watchsimulator|watchos] [arm64|arm64_32] [Debug|Release] [simulator name] [mwm] [zooms]
#                     [minLat,minLon,maxLat,maxLon]
# Defaults: watchsimulator arm64 Release "Apple Watch Series 12 (46mm)".
set -euo pipefail

SDK=${1:-watchsimulator}
ARCH=${2:-arm64}
CONFIG=${3:-Release}
SIMULATOR=${4:-"Apple Watch Series 12 (46mm)"}
OMIM_ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
MWM=${5:-$OMIM_ROOT/data/minsk-pass.mwm}
ZOOMS=${6:-12,14,15,16,17}
BBOX=${7:-}
SCRIPTS="$OMIM_ROOT/iphone/Watch/scripts"

PRODUCTS=$("$SCRIPTS/build_core.sh" "$SDK" "$ARCH" "$CONFIG" | tail -1)
echo "Building watch_core_bench" >&2
"$SCRIPTS/compile_for_watch.sh" "$SDK" "$ARCH" "$CONFIG" "$PRODUCTS" "$PRODUCTS/watch_core_bench" \
  "$OMIM_ROOT/libs/wearable/watch_core_bench/watch_core_bench.cpp" "$OMIM_ROOT/libs/drape_frontend/stylist.cpp"
ls -l "$PRODUCTS/watch_core_bench"

if [ "$SDK" = watchsimulator ]; then
  xcrun simctl boot "$SIMULATOR" 2>/dev/null || true
  xcrun simctl spawn "$SIMULATOR" "$PRODUCTS/watch_core_bench" "$OMIM_ROOT/data" "$MWM" "$ZOOMS" ${BBOX:+"$BBOX"}
fi
