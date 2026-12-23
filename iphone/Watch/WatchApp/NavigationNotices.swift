import SwiftUI

/// A notice over the map (WatchNotice): off the route, recalculating.
struct StatusPanel: View {
  @Environment(\.palette) private var palette
  let text: String
  let systemImage: String?
  let color: Color
  /// The text's without its own.
  var imageColor: Color?
  /// Turns the image, degrees clockwise: an arrow pointing a way.
  var imageRotation: Double = 0
  /// A number under the text, never running with it nor cut (V-45): the distance back to the route. Beside the side
  /// panel one line has no room for both.
  var value: String?
  /// The text shrinks down to this share before it runs.
  var fitScale: CGFloat = 1

  var body: some View {
    HStack(spacing: 6) {
      if let systemImage {
        Image(systemName: systemImage)
          .rotationEffect(.degrees(imageRotation))
          .foregroundStyle(imageColor ?? palette.noticeText)
      } else {
        ProgressView()
          .frame(width: 16, height: 16)
      }
      VStack(alignment: .leading, spacing: 0) {
        MarqueeText(text: text, fitScale: fitScale)
        if let value {
          Text(value)
            .font(.system(size: 15, weight: .bold, design: .rounded).monospacedDigit())
            .lineLimit(1)
        }
      }
      Spacer(minLength: 0)
    }
    .font(.system(size: 13, weight: .semibold))
    .foregroundStyle(palette.noticeText)
    .padding(.horizontal, 8)
    .frame(height: value == nil ? 28 : 40)
    .background(color, in: RoundedRectangle(cornerRadius: 12))
    // A tap on it is of the notice, not of the map under it, where it dropped a pin.
    .onTapGesture {}
    // One element of the text: hidden, the symbol was still read by its own name ("Location North") before it.
    .accessibilityElement(children: .ignore)
    .accessibilityLabel([text, value].compactMap { $0 }.joined(separator: ", "))
  }
}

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

/// A mark dropped, or the one already at this spot: its number, for a few seconds.
struct MarkPanel: View {
  @Environment(\.palette) private var palette
  let mark: WatchMark

  var body: some View {
    // The number on a line of its own: beside the side panel the word leaves it no room.
    StatusPanel(text: L("watch_mark"), systemImage: "mappin", color: palette.noticeSurface,
                imageColor: palette.accent, value: "\(mark.number)", fitScale: 0.75)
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
