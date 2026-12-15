#!/usr/bin/env bash
# Copies maps into the debug watch app's maps directory on a Wear OS watch or emulator, until the watch downloads
# them itself (docs/WEARABLES_WEAROS.md, step W2). The app must be installed; open it again afterwards.
#
# Usage: copy_maps_to_watch.sh <adb serial> <map.mwm>...
# Example: copy_maps_to_watch.sh emulator-5556 data/World.mwm data/WorldCoasts.mwm path/to/Country.mwm
set -euo pipefail

SERIAL=$1
shift
ADB=("${ANDROID_HOME:-$HOME/Library/Android/sdk}/platform-tools/adb" -s "$SERIAL")
PACKAGE=${PACKAGE:-app.organicmaps.debug}
TMP=/data/local/tmp

"${ADB[@]}" shell run-as "$PACKAGE" mkdir -p files/maps
for map in "$@"; do
  name=$(basename "$map")
  "${ADB[@]}" push -q "$map" "$TMP/$name"
  "${ADB[@]}" shell run-as "$PACKAGE" cp "$TMP/$name" "files/maps/$name"
  "${ADB[@]}" shell rm "$TMP/$name"
  echo "Copied $name"
done
"${ADB[@]}" shell run-as "$PACKAGE" ls -l files/maps
