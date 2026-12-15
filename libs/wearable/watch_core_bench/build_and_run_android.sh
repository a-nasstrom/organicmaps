#!/usr/bin/env bash
# Builds watch_core_bench for Android with the NDK and runs it on a Wear OS watch or emulator through adb.
#
# Usage: build_and_run_android.sh [arm64-v8a|armeabi-v7a] [adb serial] [mwm] [zooms] [minLat,minLon,maxLat,maxLon]
# Defaults: arm64-v8a, the only adb device, data/minsk-pass.mwm.
# Needs ANDROID_HOME (default ~/Library/Android/sdk) with an NDK; BUILD_DIR overrides the core's build directory.
set -euo pipefail

ABI=${1:-arm64-v8a}
SERIAL=${2:-}
OMIM_ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
MWM=${3:-$OMIM_ROOT/data/minsk-pass.mwm}
ZOOMS=${4:-12,14,15,16,17}
BBOX=${5:-}
ANDROID_HOME=${ANDROID_HOME:-$HOME/Library/Android/sdk}
NDK=${ANDROID_NDK:-$(ls -d "$ANDROID_HOME"/ndk/* | sort -V | tail -1)}
BUILD_DIR=${BUILD_DIR:-$OMIM_ROOT/build-wear-bench-$ABI}
ADB=("$ANDROID_HOME/platform-tools/adb" ${SERIAL:+-s "$SERIAL"})
DEVICE_DIR=/data/local/tmp/watch_core_bench

case "$ABI" in
  arm64-v8a) TARGET=aarch64-none-linux-android26 ;;
  armeabi-v7a) TARGET=armv7a-none-linux-androideabi26 ;;
  *) echo "Unsupported ABI $ABI" >&2; exit 2 ;;
esac

echo "Building the core for $ABI in $BUILD_DIR" >&2
cmake -G Ninja -S "$OMIM_ROOT" -B "$BUILD_DIR" -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_static -DANDROID_TOOLCHAIN=clang \
  -DCMAKE_CXX_FLAGS="-fexceptions -frtti" -DBUILD_TESTING=OFF -DSKIP_TOOLS=ON -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$BUILD_DIR" --target wearable >/dev/null

echo "Building watch_core_bench" >&2
CXX=$(ls -d "$NDK"/toolchains/llvm/prebuilt/*/bin/clang++ | head -1)
"$CXX" --target="$TARGET" -std=c++23 -O3 -ffast-math -fexceptions -frtti -DRELEASE -DNDEBUG -DUCONFIG_USE_LOCAL \
  -I"$OMIM_ROOT" -I"$OMIM_ROOT/libs" -I"$OMIM_ROOT/3party/icu" -I"$OMIM_ROOT/3party/icu/icu/icu4c/source/common" \
  -isystem "$OMIM_ROOT/3party/boost_headers" -isystem "$OMIM_ROOT/3party/utfcpp/source" \
  -isystem "$OMIM_ROOT/3party/glaze/include" \
  -o "$BUILD_DIR/watch_core_bench" \
  "$OMIM_ROOT/libs/wearable/watch_core_bench/watch_core_bench.cpp" \
  "$OMIM_ROOT/libs/wearable/watch_core_bench/bench_platform_android.cpp" \
  "$OMIM_ROOT/libs/drape_frontend/stylist.cpp" \
  -Wl,--start-group $(find "$BUILD_DIR/libs" "$BUILD_DIR/3party" -name '*.a') -Wl,--end-group \
  -static-libstdc++ -llog -lz
ls -l "$BUILD_DIR/watch_core_bench" >&2

echo "Running on $("${ADB[@]}" shell getprop ro.product.model | tr -d '\r')" >&2
"${ADB[@]}" shell mkdir -p "$DEVICE_DIR/data"
"${ADB[@]}" push -q "$BUILD_DIR/watch_core_bench" "$DEVICE_DIR/"
for f in classificator.txt types.txt colors.txt patterns.txt 'drules_*.bin' 'icudt*.dat'; do
  for path in "$OMIM_ROOT"/data/$f; do
    [ -e "$path" ] && "${ADB[@]}" push -q "$path" "$DEVICE_DIR/data/"
  done
done
"${ADB[@]}" push -q "$MWM" "$DEVICE_DIR/"
"${ADB[@]}" shell "$DEVICE_DIR/watch_core_bench" "$DEVICE_DIR/data" "'$DEVICE_DIR/$(basename "$MWM")'" "$ZOOMS" ${BBOX:+"$BBOX"}
