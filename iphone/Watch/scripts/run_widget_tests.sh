#!/usr/bin/env bash
# Builds and runs on the Mac the tests of what the watch app writes for its widgets and of its rules of a workout.
set -euo pipefail

WATCH=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
xcrun --sdk macosx swiftc -parse-as-library -swift-version 5 "$WATCH/Widgets/WidgetState.swift" \
  "$WATCH/WidgetTests/WidgetStateTests.swift" "$WATCH/WatchApp/WorkoutRules.swift" \
  "$WATCH/WidgetTests/WorkoutRulesTests.swift" -o "$OUT/tests"
"$OUT/tests"
