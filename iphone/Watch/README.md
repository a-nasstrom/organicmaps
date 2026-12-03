# Watch

Organic Maps for Apple Watch. Planned layout:

- `Watch.xcodeproj`: separate project, added to `xcode/omim.xcworkspace`.
- `WatchApp/`: SwiftUI app (map, navigation, settings).
- `WatchCoreApi/`: Objective-C++ bridge to `libs/wearable` and the CoreGraphics + CoreText backend
  for `cpu_render::Canvas`.
- `Shared/`: phone <-> watch message types, used by the watch app and by `iphone/Maps/Core/Watch/`.
  Field names match `android/libs/wear-protocol`.
- `WatchTests/`.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
