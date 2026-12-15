#!/usr/bin/env bash
# Builds the core static libraries the watch needs, with the per-library projects in xcode/.
# Usage: build_core.sh [watchsimulator|watchos] [arm64|arm64_32] [Debug|Release]
# Prints the products directory on the last line. Output goes to $BUILD_DIR (default: build-watchos).
set -euo pipefail

SDK=${1:-watchsimulator}
ARCH=${2:-arm64}
CONFIG=${3:-Release}
OMIM_ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
BUILD_DIR=${BUILD_DIR:-$OMIM_ROOT/build-watchos}/$SDK-$ARCH-$CONFIG
# As the watch app links them (Watch.xcodeproj).
LIBS=(base geometry coding expat icu minizip succinct timezone platform indexer
  opening_hours routing_common traffic transit storage routing sperr terrain ge0
  pugixml open_location_code editor search)

mkdir -p "$BUILD_DIR/logs"
for lib in "${LIBS[@]}"; do
  echo "Building $lib for $SDK $ARCH $CONFIG" >&2
  if ! xcodebuild -project "$OMIM_ROOT/xcode/$lib/$lib.xcodeproj" -target "$lib" -sdk "$SDK" -configuration "$CONFIG" \
      ARCHS="$ARCH" ONLY_ACTIVE_ARCH=NO SYMROOT="$BUILD_DIR" OBJROOT="$BUILD_DIR/obj" build \
      > "$BUILD_DIR/logs/$lib.log" 2>&1; then
    grep -E "error:" "$BUILD_DIR/logs/$lib.log" | sort -u | head -20 >&2
    exit 1
  fi
done
echo "$BUILD_DIR/$CONFIG-$SDK"
