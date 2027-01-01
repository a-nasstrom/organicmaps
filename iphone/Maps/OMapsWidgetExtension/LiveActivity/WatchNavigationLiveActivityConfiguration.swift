import SwiftUI
import WidgetKit

@available(iOS 18.0, *)
struct WatchNavigationLiveActivityConfiguration: Widget {
  var body: some WidgetConfiguration {
    ActivityConfiguration(for: WatchNavigationLiveActivityAttributes.self) { context in
      WatchNavigationLiveActivityView(tile: context.state, isStale: context.isStale)
        .widgetURL(WatchProtocol.navigationLink)
    } dynamicIsland: { context in
      let tile = context.state
      let isStale = context.isStale
      return DynamicIsland {
        DynamicIslandExpandedRegion(.bottom) {
          TileRow(tile: tile, isStale: isStale)
            .padding(.horizontal, 8)
        }
      } compactLeading: {
        TileSign(tile: tile, size: 20)
      } compactTrailing: {
        TileDistance(tile: tile, isStale: isStale, size: 16)
      } minimal: {
        TileSign(tile: tile, size: 18)
      }
      .widgetURL(WatchProtocol.navigationLink)
    }
    // The watch's Smart Stack.
    .supplementalActivityFamilies([.small])
  }
}
