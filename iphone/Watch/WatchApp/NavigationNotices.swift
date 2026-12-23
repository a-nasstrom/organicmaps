import SwiftUI

/// A lap ended: its number and moving time, for a few seconds. Dark, not of the laps' yellow: it also lies over the
/// controls, Pause yellow among them.
struct LapPanel: View {
  @Environment(\.palette) private var palette
  let lap: WatchLap

  var body: some View {
    let time = Duration.seconds(lap.seconds)
      .formatted(.time(pattern: lap.seconds >= 3600 ? .hourMinuteSecond : .minuteSecond))
    StatusPanel(text: "\(L("watch_lap")) \(lap.number) · \(time)", systemImage: "flag.2.crossed.fill",
                color: palette.noticeSurface, imageColor: palette.pause)
  }
}

/// The finish close to the sunset (within the estimate's margin), after it or in the dark: its words.
struct DaylightWarning: Equatable {
  let light: WatchArrivalLight
  let sunset: Date?

  var text: String {
    let words = switch light {
    case .afterDark: L("watch_arrival_after_dark")
    case .nearSunset: L("watch_arrival_near_sunset")
    default: L("watch_arrival_after_sunset")
    }
    guard let sunset else { return words }
    return "\(words) · \(L("watch_sunset")) \(sunset.formatted(date: .omitted, time: .shortened))"
  }

  var isDark: Bool {
    light == .afterDark
  }
}

/// The route being planned, in the middle of the map, so that the wait is visible; cancel stops it.
struct PlanningPanel: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    WaitPanel(text: L("watch_route_calculating"), name: navigator.destination?.name, onCancel: navigator.cancel)
  }
}

/// Go waits for a recent position (review 9 P1-5): said over the planned route's map, with Cancel, as on Wear OS.
struct PositionWaitPanel: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    WaitPanel(text: L("watch_waiting_for_gps"), name: nil, onCancel: navigator.cancelWaitingForPosition)
      .overMap()
  }
}

private struct WaitPanel: View {
  @Environment(\.palette) private var palette
  let text: String
  let name: String?
  let onCancel: () -> Void

  var body: some View {
    VStack(spacing: 8) {
      ProgressView()
      MarqueeText(text: text)
        .font(.headline)
      if let name, !name.isEmpty {
        Text(name)
          .font(.footnote)
          .foregroundStyle(.secondary)
          .lineLimit(2)
          .multilineTextAlignment(.center)
      }
      Button(L("cancel"), role: .cancel, action: onCancel)
    }
    .padding(12)
    .background(palette.panel.opacity(0.85), in: RoundedRectangle(cornerRadius: 16))
    .padding(.horizontal, 10)
  }
}
