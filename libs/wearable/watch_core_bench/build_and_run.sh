#!/usr/bin/env bash
# Builds the watch core libraries and watch_core_bench for watchOS, and runs the bench in a watch
# simulator when building for the simulator.
#
# Usage: build_and_run.sh [watchsimulator|watchos] [arm64|arm64_32] [Debug|Release] [simulator name] [mwm] [zooms]
#                     [minLat,minLon,maxLat,maxLon]
# Defaults: watchsimulator arm64 Release "Apple Watch Series 12 (46mm)".
# Output goes to $BUILD_DIR (default: build-watchos in the repository root).
set -euo pipefail

SDK=${1:-watchsimulator}
ARCH=${2:-arm64}
CONFIG=${3:-Release}
SIMULATOR=${4:-"Apple Watch Series 12 (46mm)"}

OMIM_ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
MWM=${5:-$OMIM_ROOT/data/minsk-pass.mwm}
ZOOMS=${6:-12,14,15,16,17}
BBOX=${7:-}
BUILD_DIR=${BUILD_DIR:-$OMIM_ROOT/build-watchos}/$SDK-$ARCH-$CONFIG
LIBS=(base geometry coding expat icu minizip succinct timezone platform indexer)
DEPLOYMENT_TARGET=10.0

mkdir -p "$BUILD_DIR/logs"
for lib in "${LIBS[@]}"; do
  echo "Building $lib for $SDK $ARCH $CONFIG"
  if ! xcodebuild -project "$OMIM_ROOT/xcode/$lib/$lib.xcodeproj" -target "$lib" -sdk "$SDK" -configuration "$CONFIG" \
      ARCHS="$ARCH" ONLY_ACTIVE_ARCH=NO SYMROOT="$BUILD_DIR" OBJROOT="$BUILD_DIR/obj" build \
      > "$BUILD_DIR/logs/$lib.log" 2>&1; then
    grep -E "error:" "$BUILD_DIR/logs/$lib.log" | sort -u | head -20
    exit 1
  fi
done

PRODUCTS="$BUILD_DIR/$CONFIG-$SDK"
if [ "$SDK" = watchsimulator ]; then
  TARGET="$ARCH-apple-watchos$DEPLOYMENT_TARGET-simulator"
else
  TARGET="$ARCH-apple-watchos$DEPLOYMENT_TARGET"
fi
if [ "$CONFIG" = Debug ]; then
  DEFINES=(-DDEBUG -O0 -g)
else
  DEFINES=(-DRELEASE -DNDEBUG -O3)
fi

echo "Building watch_core_bench"
xcrun -sdk "$SDK" clang++ -target "$TARGET" -std=c++23 "${DEFINES[@]}" \
  -I "$OMIM_ROOT" -I "$OMIM_ROOT/libs" -I "$OMIM_ROOT/3party/boost_headers" -I "$OMIM_ROOT/3party/glaze/include" \
  -I "$OMIM_ROOT/3party/utfcpp/source" -I "$OMIM_ROOT/3party/fast_float/include" \
  "$OMIM_ROOT/libs/wearable/watch_core_bench/watch_core_bench.cpp" \
  "$OMIM_ROOT/libs/drape_frontend/stylist.cpp" \
  -L "$PRODUCTS" -lindexer -lplatform -lcoding -lgeometry -lbase -ltimezone -lsuccinct -licu -lexpat -lz \
  -F "$PRODUCTS" -framework minizip -Wl,-rpath,"$PRODUCTS" \
  -framework Foundation -framework WatchKit -framework Network -framework CFNetwork -framework Security \
  -o "$PRODUCTS/watch_core_bench"
ls -l "$PRODUCTS/watch_core_bench"

if [ "$SDK" = watchsimulator ]; then
  xcrun simctl boot "$SIMULATOR" 2>/dev/null || true
  xcrun simctl spawn "$SIMULATOR" "$PRODUCTS/watch_core_bench" "$OMIM_ROOT/data" "$MWM" "$ZOOMS" ${BBOX:+"$BBOX"}
fi
