#!/usr/bin/env bash
# Compiles and links a command-line binary for watchOS against the libraries from build_core.sh.
# Usage: compile_for_watch.sh <sdk> <arch> <config> <products dir> <output> <sources...>
set -euo pipefail

SDK=$1 ARCH=$2 CONFIG=$3 PRODUCTS=$4 OUTPUT=$5
shift 5
OMIM_ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
DEPLOYMENT_TARGET=10.0

if [ "$SDK" = watchsimulator ]; then
  TARGET="$ARCH-apple-watchos$DEPLOYMENT_TARGET-simulator"
else
  TARGET="$ARCH-apple-watchos$DEPLOYMENT_TARGET"
fi
if [ "$CONFIG" = Debug ]; then
  FLAGS=(-DDEBUG -O0 -g)
else
  FLAGS=(-DRELEASE -DNDEBUG -O3)
fi

xcrun -sdk "$SDK" clang++ -target "$TARGET" -std=c++23 "${FLAGS[@]}" \
  -I "$OMIM_ROOT" -I "$OMIM_ROOT/libs" -I "$OMIM_ROOT/3party/boost_headers" -I "$OMIM_ROOT/3party/glaze/include" \
  -I "$OMIM_ROOT/3party/utfcpp/source" -I "$OMIM_ROOT/3party/fast_float/include" \
  "$@" \
  -L "$PRODUCTS" -lsearch -leditor -lpugixml -lopen_location_code -lge0 -lrouting -lstorage -lterrain -lsperr -ltransit -ltraffic -lrouting_common -lopening_hours \
  -lindexer -lplatform -lcoding -lgeometry -lbase -ltimezone -lsuccinct -licu -lexpat -lz \
  -F "$PRODUCTS" -framework minizip -Wl,-rpath,"$PRODUCTS" \
  -framework Foundation -framework WatchKit -framework Network -framework CFNetwork -framework Security \
  -o "$OUTPUT"
