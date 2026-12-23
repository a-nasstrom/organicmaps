import SwiftUI

/// What is left of the route, as at the bottom of the phone's navigation screen.
struct RemainingView: View {
  @Environment(\.palette) private var palette
  let details: WatchNavigationDetails
  /// Of the workout of the navigation on the watch.
  var heartRate: Double?
  /// The heart's zone's, when it is known.
  var heartColor: Color?
  /// Paused: told at the line's start, the automatic pause by its own sign.
  var isPaused = false
  var isAutoPause = false
  /// No position for a while: told instead of a stop, the distance dimmed as the last one known.
  var isPositionLost = false

  /// One line over a thin progress bar: the distance left, then the climbing and the heart rate while they fit.
  /// The time left and the arrival are on the metrics' first page, a tap away.
  var body: some View {
    VStack(spacing: 2) {
      ViewThatFits(in: .horizontal) {
        line(ascent: true, heart: true)
        line(ascent: false, heart: true)
        line(ascent: false, heart: false)
      }
      if let completion = details.completion {
        // Thinner than the system progress bar.
        Capsule()
          .fill(palette.progressLeft)
          .overlay(alignment: .leading) {
            GeometryReader { geometry in
              Capsule()
                .fill(palette.progressDone)
                .frame(width: geometry.size.width * completion)
            }
          }
          .frame(height: 2)
      }
    }
    .lineLimit(1)
    .padding(.horizontal, 10)
    .padding(.vertical, 3)
    .background(palette.panel.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
  }

  private func line(ascent showsAscent: Bool, heart showsHeart: Bool) -> some View {
    HStack(spacing: 6) {
      if isPositionLost {
        Image(systemName: "location.slash.fill")
          .foregroundStyle(palette.accent)
      } else if isPaused {
        Image(systemName: isAutoPause ? "pause.circle" : "pause.fill")
          .foregroundStyle(palette.pause)
          .accessibilityLabel(L(isAutoPause ? "watch_auto_pause" : "watch_paused"))
      }
      // On the approach: what is left to the route's start, in the approach's green.
      if details.toStart == true {
        Text(L("watch_to_start"))
          .foregroundStyle(palette.good)
      }
      if let distance = details.remainingDistance {
        Text(distance.formatted)
          .font(.system(size: 13, weight: .semibold, design: .rounded))
          .opacity(isPositionLost ? 0.5 : 1)
      }
      // The climbing left, as outdoor apps show it.
      if showsAscent, let ascent = details.remainingAscent, ascent > 0 {
        Text("↗ \(Measurement.altitude(ascent))")
      }
      if showsHeart, let heartRate {
        HStack(spacing: 1) {
          Image(systemName: "heart.fill")
            .foregroundStyle(heartColor ?? palette.heart)
          Text("\(Int(heartRate.rounded()))")
        }
      }
    }
    .font(.system(size: 11, design: .rounded).monospacedDigit())
    .fixedSize()
  }
}

/// A workout without a route at the bottom of the map: its time, distance and heart rate.
struct WorkoutPanel: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession

  /// One line, as thin as the navigation's.
  var body: some View {
    HStack(spacing: 6) {
      // No position for a while, or its first seconds (a pause not settled): not the user's stop. Whole on 40 mm,
      // before the distance.
      if navigator.isPositionLost || navigator.isPauseProvisional || navigator.isWaitingToResume {
        Label(L("watch_waiting_for_gps"), systemImage: "location.slash.fill")
          .font(.system(size: 13, weight: .semibold))
          .foregroundStyle(palette.accent)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
          .layoutPriority(1)
      } else if navigator.isPaused {
        // The time stands: the user's pause told apart from the automatic one, as on Wear OS.
        let isAuto = navigator.pause == .byItself
        Label(L(isAuto ? "watch_auto_pause" : "watch_paused"), systemImage: isAuto ? "pause.circle" : "pause.fill")
          .font(.system(size: 13, weight: .semibold))
          .foregroundStyle(palette.pause)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
      } else if let start = navigator.startTime {
        Text(timerInterval: start ... .distantFuture, countsDown: false)
          .font(.system(size: 13, weight: .semibold, design: .rounded).monospacedDigit())
          .foregroundStyle(palette.pause)
      }
      Text(WatchDistance(value: navigator.traveledDistance, unit: .meters).formatted)
        .opacity(navigator.isPositionLost ? 0.5 : 1)
      if let heartRate = workout.metrics.heartRate {
        Text("\(Image(systemName: "heart.fill"))\(Int(heartRate.rounded()))")
          .foregroundStyle(workout.color(ofHeartRate: heartRate) ?? palette.heart)
      }
    }
    .font(.system(size: 11, design: .rounded).monospacedDigit())
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .padding(.horizontal, 10)
    .padding(.vertical, 4)
    .background(palette.panel.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
  }
}
