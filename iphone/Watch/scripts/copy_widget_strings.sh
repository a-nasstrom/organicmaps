#!/usr/bin/env bash
# A build phase of OMapsWatchWidgets: the few strings of the app that the widgets need, in all its languages.
set -euo pipefail

KEYS='map|start_track_recording|watch_arrival|watch_menu_start|watch_paused|watch_pause|watch_workout'
KEYS+='|watch_workout_walk|routing_options_cycling'

for language in "$SRCROOT"/WatchApp/LocalizedStrings/*.lproj; do
  to="$TARGET_BUILD_DIR/$UNLOCALIZED_RESOURCES_FOLDER_PATH/$(basename "$language")"
  mkdir -p "$to"
  grep -E "^\"($KEYS)\" = " "$language/Localizable.strings" > "$to/Localizable.strings"
done
