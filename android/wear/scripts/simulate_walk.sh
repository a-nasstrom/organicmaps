#!/usr/bin/env bash
# Walks a Wear OS emulator along points, as `xcrun simctl location start` walks the watch simulator ("GPS
# simulator" in docs/WEARABLES_FEATURES.md): one position per point of the test GPS provider at the given speed.
# The emulator's own `geo fix` gives every position a course of 0 and `geo nmea` gives none at all; the test
# provider's positions come without a course or a speed, so the app takes the course from the last positions, as it
# does with positions from a phone. Take the points from wearable_gps_simulator for its drifting noise, e.g. in zsh
#
#   P=$(build/wearable_gps_simulator --noise 15 --seed 3 --step 20 42.5063,1.5218 42.5075,1.5300)
#   android/wear/scripts/simulate_walk.sh emulator-5556 1.4 ${=P}
#
# Open the app with the platform's GPS first (debug builds; the emulators' fused provider stops the GPS of a watch
# that never moves, and a paired watch takes the phone's positions):
#
#   adb shell am start -n app.organicmaps.debug/app.organicmaps.wear.MapActivity --ez platformGps true
#
# Usage: simulate_walk.sh <adb serial> <speed m/s> LAT,LON...
set -euo pipefail

SERIAL=$1
SPEED=$2
shift 2
ADB=("${ANDROID_HOME:-$HOME/Library/Android/sdk}/platform-tools/adb" -s "$SERIAL")

# The test provider takes the GPS's place; adb may set it on an emulator.
"${ADB[@]}" shell appops set com.android.shell android:mock_location allow
"${ADB[@]}" shell cmd location providers add-test-provider gps >/dev/null 2>&1 || true
"${ADB[@]}" shell cmd location providers set-test-provider-enabled gps true

previous=
for point in "$@"; do
  if [ -n "$previous" ]; then
    # The pause for the distance from the last point at the speed, on a sphere of the Earth's mean radius.
    pause=$(awk -v p="$previous" -v q="$point" -v speed="$SPEED" 'BEGIN {
      split(p, a, ","); split(q, b, ","); r = 3.14159265 / 180
      x = (b[2] - a[2]) * r * cos((a[1] + b[1]) / 2 * r); y = (b[1] - a[1]) * r
      printf "%.2f", 6371000 * sqrt(x * x + y * y) / speed }')
    sleep "$pause"
  fi
  "${ADB[@]}" shell cmd location providers set-test-provider-location gps --location "$point" --accuracy 5
  previous=$point
done
