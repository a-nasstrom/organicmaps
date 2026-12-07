# Watch

Organic Maps for Apple Watch: a watchOS app (watchOS 10+) that draws offline maps on the watch with
the CPU renderer from `libs/cpu_render`, builds routes on the watch and works with the iPhone app.
It runs without the phone once maps are on the watch.

- `Watch.xcodeproj`: the `OMapsWatch` scheme in `xcode/omim.xcworkspace`. It references the core
  library projects in `xcode/` and builds them for the watch.
- `WatchApp/`: SwiftUI app.
  - Map: drag to pan, Digital Crown, double tap and optional "+" and "-" buttons to zoom, the user's
    position with the arrow of the direction (the course when moving, the compass otherwise) and a
    button to follow it, bookmarks, tracks and the route. A tap selects a named object, a long tap any
    point, as on the phone: its name or coordinates, the distance, a route there and sharing it.
  - Menu, as the phone's: map styles and layers (the outdoors style, the hiking and cycling routes,
    the terrain: contour lines and hill shading, its files downloaded per map); download maps (near
    me, search, the countries tree, or from the iPhone; swipe to delete, update when outdated);
    bookmarks and tracks from the iPhone, shown or hidden per list, a route to a bookmark, guidance
    along a track; import of bookmarks and tracks (the lists of the iPhone, where GPX and KML files are
    opened); trails nearby with their elevation profile, to view or follow; share my location;
    settings; stop navigation.
  - Settings, those of the phone that apply on the watch: appearance (light, dark, automatic by the
    sun), units, zoom buttons, 3D buildings, where bookmark names go, a large font, transliteration,
    auto zoom, taps before turns (instead of voice instructions), confirming a stop, the roads to avoid per type of
    route, mobile data.
  - Navigation, as on the phone: the route preview with its length and ascent and an overview with
    the time, arrival and elevation profile; then the next turn, its distance and street, the turn
    after it, what is left with the arrival and progress, and taps on the wrist before turns.
    Stops are added from a place or a bookmark ("Add stop", before the finish, numbered on the map)
    and removed in the route overview; a new finish keeps them, as on the phone. A tap on the map
    picks what is nearer to the finger: a trail under it rather than a label beside it.
    A track opens with its shape, length and distance, and is followed from its nearer end (the other
    way by the overview's reverse button). While navigating, the map comes back to the position 10 s
    after it is moved, and at once with the wrist down. The menu lists the items used on the way
    first; deleting a list is asked first. The menu and the position buttons sit in the top bar over
    a shade that keeps the clock readable; the shade and the zoom buttons follow the map's light or
    dark style (the Appearance setting: by the sun, light or dark; the watch has no system one).
    The map turns with the user, the position low on the screen; the route being planned and
    recalculated is shown, the first instruction comes right at the start, off the route the
    distance back to it, the climbing left, and a summary on arrival.
    The position is followed, zoomed by the speed, and the route rebuilt when the user leaves it;
    tracks and trails get turn hints where they bend. Navigation runs as a workout
    (`WorkoutSession.swift`), so it goes on with the wrist down: the screen stays on dimmed (Always
    On) without the buttons, and the map ignores taps. A tap on what is left opens the workout's
    metrics: time, heart rate, distance, average speed, steps and active energy, with the position
    on the elevation chart, and at its end the controls of the Workout app: lock the screen against
    touches (water lock) and stop. Navigation stops, there or from the menu, after "Stop navigation?"
    (turned off in the settings, as the Workout app's End Workout Confirmation) and shows its
    summary as the Fitness app shows a workout: the totals, the heart rate, speed and elevation
    charts, the splits per kilometer or mile and the way on the map (`WorkoutSummary.swift`). The
    last 30 are kept under Workouts in the menu, listed with the shape of the way, as the workout
    apps do; trails nearby and tracks are listed with their shapes too. A workout also starts
    without a route (Start workout in the menu): the way is recorded, and Back to start, as the
    Compass app's Backtrack, leads to where it began the way the user came or by the shortest route,
    during a navigation too. The heart rate, steps and energy are measured and the workout saved to
    Health only when the user allows it; the distance then comes from the GPS positions. When the
    iPhone navigates, its route and next turn are shown instead.
  - The elevation charts mark the position on the route or the tapped point of a trail; a tap on a
    chart shows the distance and height there, and from the mark how far and how high it is.
  - `PhoneLink.swift`: WatchConnectivity on the watch; `WatchLibrary.swift`: maps and bookmark lists
    stored on the watch; `Navigator.swift`: routes built on the watch; `NavigationViews.swift`: the
    navigation screen, the route overview, the elevation chart and a selected place;
    `SettingsScreen.swift`: the settings.
  - `LocalizedStrings/`: generated from `data/strings/strings.txt` (tag `apple-watch`), do not edit.
- `WatchCoreApi/`: Objective-C++ bridge. `MWMWatchMap` owns `wearable::WearableFramework` and draws
  frames from cached tile images; `MWMWatchRouter` builds routes and guides along them;
  `WatchCanvas` is the CoreGraphics + CoreText backend.
- `Shared/`: phone <-> watch message types, compiled into both apps. The phone side is
  `iphone/Maps/Core/Watch/`; a bookmarks list, an imported GPX too, goes to the watch with "Send to
  Apple Watch" in the list's menu on the phone.
- `scripts/`: command-line builds of the core for watchOS, core tests in the watch simulator, copying
  maps to a simulator.
- Planned: `WatchTests/`.

## Build and run

```bash
xcodebuild -workspace xcode/omim.xcworkspace -scheme OMapsWatch -configuration Debug \
  -destination 'platform=watchOS Simulator,name=Apple Watch Series 12 (46mm)' build
```

Or open the workspace in Xcode and run `OMapsWatch`. The iPhone app (`OMaps`) embeds the watch app and
builds it too. For a real watch, set your team and bundle ids in the Signing settings of both
targets; the watch app's bundle id is the iPhone app's id plus `.watchkitapp`.

The iPhone and the watch app see each other only when the watch app comes from the iPhone app's
bundle. In a paired simulator, install the iPhone app, then the embedded watch app:

```bash
APP="<DerivedData>/Build/Products/Debug-iphonesimulator/Organic Maps (Debug).app"
xcrun simctl install "iPhone 18 Pro Max" "$APP"
xcrun simctl install "Apple Watch Series 12 (46mm)" "$APP/Watch/OMapsWatch.app"
```

The app shows maps from its Documents folder. They are downloaded by the watch (Maps -> Download) or
come from the iPhone (Maps -> From iPhone). The simulators deliver files from the phone to the watch
daemon but not to the app, so in the simulator download maps or copy them (World maps for zooms below
10, country maps above):

```bash
iphone/Watch/scripts/copy_maps_to_simulator.sh "Apple Watch Series 12 (46mm)" data/World.mwm data/WorldCoasts.mwm path/to/Country.mwm
```

The simulator's location can be set with `xcrun simctl location <simulator> set <lat>,<lon>`. A start
position can be passed as launch arguments: `-WatchMapLatitude 53.9 -WatchMapLongitude 27.56 -WatchMapZoom 15`.

## Tests

```bash
iphone/Watch/scripts/run_core_tests.sh Debug
```

builds `cpu_render_tests` and `wearable_tests` for the watch simulator and runs them there. The same
tests are part of the desktop CMake build.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
