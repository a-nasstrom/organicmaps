# Watch

Organic Maps for Apple Watch: an independent watchOS app (watchOS 10+) that draws offline maps on
the watch with the CPU renderer from `libs/cpu_render`.

- `Watch.xcodeproj`: the `OMapsWatch` scheme in `xcode/omim.xcworkspace`. It references the core
  library projects in `xcode/` and builds them for the watch.
- `WatchApp/`: SwiftUI app. Map with drag to pan, Digital Crown and double tap to zoom, the user's
  position and a button to follow it.
- `WatchCoreApi/`: Objective-C++ bridge. `MWMWatchMap` owns `wearable::WearableFramework` and draws
  frames from cached tile images; `WatchCanvas` is the CoreGraphics + CoreText backend.
- `scripts/`: command-line builds of the core for watchOS, core tests in the watch simulator, copying
  maps to a simulator.
- Planned: `Shared/` with phone <-> watch message types (field names as in
  `android/libs/wear-protocol`), `WatchTests/`.

## Build and run

```bash
xcodebuild -workspace xcode/omim.xcworkspace -scheme OMapsWatch -configuration Debug \
  -destination 'platform=watchOS Simulator,name=Apple Watch Series 12 (46mm)' build
```

Or open the workspace in Xcode and run `OMapsWatch`. For a real watch, set your team and bundle id in
the target's Signing settings.

The app shows maps from its Documents folder; there is no download or phone transfer yet. For the
simulator, install the app once, then copy maps (World maps for zooms below 10, country maps above):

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
