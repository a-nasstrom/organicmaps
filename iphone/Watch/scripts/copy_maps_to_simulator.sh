#!/usr/bin/env bash
# Copies .mwm files into the Documents folder of the installed watch app in a simulator, where the app
# looks for maps. Maps are not transferred from the phone yet.
# Usage: copy_maps_to_simulator.sh <simulator name or UDID> <file.mwm>...
# Set BUNDLE_ID=app.organicmaps.watchkitapp for Release builds.
set -euo pipefail

SIMULATOR=$1
shift
BUNDLE_ID=${BUNDLE_ID:-app.organicmaps.debug.watchkitapp}
CONTAINER=$(xcrun simctl get_app_container "$SIMULATOR" "$BUNDLE_ID" data)
mkdir -p "$CONTAINER/Documents"
# Clones on APFS, so big maps take no extra space.
cp -c "$@" "$CONTAINER/Documents/"
ls -l "$CONTAINER/Documents"
