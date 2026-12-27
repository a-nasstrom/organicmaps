import SwiftUI
import WatchKit

/// The other trails under the finger are flipped through by the arrows at the sides of the map, over the card.
struct TrailFlipButtons: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  let isDarkMap: Bool

  var body: some View {
    HStack {
      if let preview = app.trailPreview, preview.trails.count > 1 {
        button("chevron.left", to: preview.flipped(by: -1), shift: -Self.shift)
        Spacer()
        button("chevron.right", to: preview.flipped(by: 1), shift: Self.shift)
      }
    }
    .frame(maxHeight: .infinity)
  }

  /// Told by the trail it leads to.
  private func button(_ image: String, to other: TrailPreview, shift: CGFloat) -> some View {
    Button { app.trailPreview = other } label: {
      Image(systemName: image)
        .font(.system(size: 16, weight: .semibold))
        .foregroundStyle(palette.primaryText)
    }
    .buttonStyle(MapCircleStyle(isDarkMap: isDarkMap, shift: shift))
    .accessibilityLabel(other.trail.name)
    .overMap()
  }

  /// What is drawn is nearer to the screen's edge than its target's middle.
  private static let shift = (SpeedDialPlaces.step - MapCircleStyle.size) / 2 - 4
}

extension WatchRouteState {
  /// What the iPhone sent as the watch tells it apart: its id, 0 when nothing is sent. A sent navigation whose route
  /// is lost for a while (a failed reroute) keeps its id.
  var navigationKey: Int64 {
    navigationId ?? 0
  }

  /// The phone's way of travel as the watch's, as the core decides it for both watches (only on foot and by bicycle);
  /// nil for the others, which the watch ignores (PhoneLink).
  var routeType: WatchRouteType? {
    guard let routerType, let type = WatchRouter.phoneRouteType(ofRouter: routerType.coreRouter) else { return nil }
    return WatchRouteType(rawValue: type.intValue)
  }

  /// The way of travel of a route the watch took: on foot or by bicycle.
  var watchType: WatchRouteType {
    routeType ?? .pedestrian
  }
}
