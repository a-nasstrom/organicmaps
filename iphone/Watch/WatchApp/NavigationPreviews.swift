import SwiftUI
import WatchKit

/// A trail tapped on the map, shown there as the phone's place page of a route, small to keep the map in
/// sight: its name, length and climbing; a tap opens its details.
struct TrailPreviewCard: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel

  var body: some View {
    if let preview = app.trailPreview {
      let trail = preview.trail
      let facts = app.previewElevation.flatMap { elevation in
        elevation.distances.last.map {
          "\(WatchDistance(value: $0.doubleValue, unit: .meters).formatted) · ↗ \(Measurement.altitude(elevation.ascent))"
        }
      }
      Button {
        app.path = [.trail(preview.index)]
      } label: {
        HStack(spacing: 6) {
          Image(systemName: trail.kind.systemImage)
            .foregroundStyle(Color(argb: trail.argb))
          VStack(alignment: .leading, spacing: 0) {
            MarqueeText(text: trail.name)
              .font(.footnote.weight(.semibold))
            if let facts {
              Text(facts)
                .font(.caption2)
                .foregroundStyle(.secondary)
            }
          }
          .lineLimit(1)
          .minimumScaleFactor(0.7)
          Spacer(minLength: 0)
        }
        .told([trail.name, facts?.signsInWords].compactMap(\.self).joined(separator: ", "))
      }
      .buttonStyle(.touchTarget(top: 6, leading: 8, bottom: 5, trailing: 8))
      .accessibilityHint(L("details"))
      .padding(.horizontal, 8)
      .padding(.vertical, 4)
      .background(palette.panel.opacity(0.8), in: RoundedRectangle(cornerRadius: 12))
    }
  }
}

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

/// The bottom bar under a trail tapped on the map: close it, or navigate along it from the tapped point.
struct TrailPreviewButtons: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel

  var body: some View {
    Button(role: .cancel) {
      app.trailPreview = nil
    } label: {
      Image(systemName: "xmark")
    }
    .accessibilityLabel(L("close"))
    Spacer()
    if let trail = app.trailPreview?.trail {
      Button {
        app.follow(trail, type: trail.kind.routeType)
      } label: {
        Image(systemName: trail.kind.routeType == .bicycle ? "bicycle" : "figure.walk")
          .foregroundStyle(palette.fillText)
      }
      .tint(palette.good)
      .accessibilityLabel(L("p2p_start"))
      .mainAction(app.path.isEmpty)
    }
  }
}

/// The way of a workout shown from its summary, as a tapped trail: its way of travel, name, length and
/// climbing; a tap opens the summary again.
struct WayPreviewCard: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel

  var body: some View {
    if let preview = app.wayPreview {
      let summary = preview.summary
      let length = WatchDistance(value: summary.distanceMeters, unit: .meters).formatted
      let facts = summary.ascentMeters.map { "\(length) · ↗ \(Measurement.altitude($0))" } ?? length
      Button {
        app.path = [.navigation(summary.id)]
      } label: {
        HStack(spacing: 6) {
          Image(systemName: summary.type.workoutImage)
            .foregroundStyle(summary.type.color)
          VStack(alignment: .leading, spacing: 0) {
            MarqueeText(text: preview.name)
              .font(.footnote.weight(.semibold))
            Text(facts)
              .font(.caption2)
              .foregroundStyle(.secondary)
          }
          .lineLimit(1)
          .minimumScaleFactor(0.7)
          Spacer(minLength: 0)
        }
        .told("\(preview.name), \(facts.signsInWords)")
      }
      .buttonStyle(.touchTarget(top: 6, leading: 8, bottom: 5, trailing: 8))
      .accessibilityHint(L("details"))
      .padding(.horizontal, 8)
      .padding(.vertical, 4)
      .background(palette.panel.opacity(0.8), in: RoundedRectangle(cornerRadius: 12))
    }
  }
}

/// The bottom bar under the way of a workout: hide it, or go along it the same way of travel.
struct WayPreviewButtons: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel

  var body: some View {
    Button(role: .cancel, action: app.hideShownWay) {
      Image(systemName: "xmark")
    }
    .accessibilityLabel(L("close"))
    Spacer()
    if let preview = app.wayPreview {
      Button(action: app.followShownWay) {
        Image(systemName: preview.followedType.systemImage)
          .foregroundStyle(palette.fillText)
      }
      .tint(palette.good)
      .accessibilityLabel(L("p2p_start"))
      .mainAction(app.path.isEmpty)
    }
  }
}

/// The bottom bar under the phone's route taken to the watch: hide it on the watch (while the phone navigates, it
/// asks whether to stop there too), and its guidance on the watch, the way of travel in green.
struct PhoneRouteButtons: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  /// The side panel tells the phone's navigation: the buttons are together in the map's part.
  let isBesidePanel: Bool
  @State private var isAskingStop = false

  var body: some View {
    Button(role: .cancel) {
      if canStopOnPhone {
        isAskingStop = true
      } else {
        app.hidePhoneRoute()
      }
    } label: {
      Image(systemName: "xmark")
    }
    .accessibilityLabel(L("watch_hide_on_watch"))
    // The iPhone ended it meanwhile: nothing left to ask.
    .onChange(of: canStopOnPhone) { _, canStop in
      if !canStop {
        isAskingStop = false
      }
    }
    .confirmationDialog(L("watch_stop_navigation_question"), isPresented: $isAskingStop, titleVisibility: .visible) {
      Button(L("watch_hide_on_watch"), action: app.hidePhoneRoute)
      Button(L("watch_stop_on_iphone"), role: .destructive, action: app.stopPhoneNavigation)
      Button(L("cancel"), role: .cancel) {}
    }
    if !isBesidePanel {
      Spacer()
    }
    Button(action: app.followPhoneRoute) {
      Image(systemName: phone.routeState.watchType.systemImage)
        .foregroundStyle(palette.fillText)
    }
    .tint(palette.good)
    .accessibilityLabel(L("p2p_start"))
    .mainAction(app.path.isEmpty)
    // The iPhone that sent its route went quiet while it navigates (PhoneLink.isPhoneLost): the watch goes on by itself
    // along the same route, as a walk or a ride by its kind, or hides it. Asked once until the iPhone is back; when it
    // comes back unanswered, the question goes and nothing else moves.
    .alert(L("watch_iphone_not_connected"), isPresented: Binding(get: { phone.asksAboutLostPhone }, set: {
      if !$0 {
        phone.answerLostPhone()
      }
    })) {
      Button(L("watch_go_on_with_watch")) {
        phone.answerLostPhone()
        app.followPhoneRoute()
      }
      Button(L("watch_hide_on_watch"), role: .cancel) {
        phone.answerLostPhone()
        app.hidePhoneRoute()
      }
    }
    .onChange(of: phone.asksAboutLostPhone) { _, isAsking in
      if isAsking {
        WKInterfaceDevice.current().play(.notification)
      }
    }
  }

  /// The iPhone navigates and ends it on the watch's word; an older iPhone app does not.
  private var canStopOnPhone: Bool {
    phone.routeState.isNavigating && phone.routeState.navigationId != nil
  }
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
