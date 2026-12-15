#!/usr/bin/env bash
# Builds cpu_render_tests and wearable_tests for the watch simulator and runs them there.
# Usage: run_core_tests.sh [Debug|Release] [simulator name] [extra test arguments, e.g. --filter=Overlay]
set -euo pipefail

CONFIG=${1:-Debug}
SIMULATOR=${2:-"Apple Watch Series 12 (46mm)"}
shift $(($# < 2 ? $# : 2))
SCRIPTS=$(cd "$(dirname "$0")" && pwd)
OMIM_ROOT=$(cd "$SCRIPTS/../../.." && pwd)
LIBS="$OMIM_ROOT/libs"

PRODUCTS=$("$SCRIPTS/build_core.sh" watchsimulator arm64 "$CONFIG" | tail -1)
CORE=("$LIBS/drape_frontend/stylist.cpp" "$LIBS/drape_frontend/relations_draw_info.cpp" "$LIBS/drape/color.cpp"
  "$LIBS/cpu_render/tile_renderer.cpp" "$LIBS/cpu_render/overlay_placer.cpp" "$LIBS/cpu_render/hillshade.cpp")

echo "Building cpu_render_tests" >&2
"$SCRIPTS/compile_for_watch.sh" watchsimulator arm64 "$CONFIG" "$PRODUCTS" "$PRODUCTS/cpu_render_tests" \
  "$LIBS/testing/testingmain.cpp" "${CORE[@]}" "$LIBS"/cpu_render/cpu_render_tests/*.cpp
echo "Building wearable_tests" >&2
# All of libs/wearable and the sources the watch app compiles itself (Watch.xcodeproj); the tests without the GPS simulator tool, which has its own main.
TESTS=()
for test in "$LIBS"/wearable/wearable_tests/*.cpp; do
  [ "$(basename "$test")" = gps_simulator_tool.cpp ] || TESTS+=("$test")
done
"$SCRIPTS/compile_for_watch.sh" watchsimulator arm64 "$CONFIG" "$PRODUCTS" "$PRODUCTS/wearable_tests" \
  "$LIBS/testing/testingmain.cpp" "${CORE[@]}" "$LIBS"/wearable/*.cpp "$LIBS/map/relation_track.cpp" \
  "$LIBS/descriptions/loader.cpp" "${TESTS[@]}"

xcrun simctl boot "$SIMULATOR" 2>/dev/null || true
WRITABLE=$(mktemp -d)
STATUS=0
for test in cpu_render_tests wearable_tests; do
  xcrun simctl spawn "$SIMULATOR" "$PRODUCTS/$test" --data_path="$WRITABLE" \
    --user_resource_path="$OMIM_ROOT/data/" "$@" || STATUS=$?
done
rm -rf "$WRITABLE"
exit $STATUS
