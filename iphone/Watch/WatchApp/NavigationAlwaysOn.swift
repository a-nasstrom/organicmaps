import SwiftUI

/// With the wrist down (Always On) no map is drawn: it would light many pixels and cost frames for a glance.
/// Only what to do next, light text on black: the next turn or the navigation's state, by the same guidance as
/// the bright screen, and what is left in minutes; recording, the minutes and the distance; above them, why the
/// workout stands, as in the panel. Raising the wrist shows the map and the details.
struct AlwaysOnScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var navigator: Navigator
  let details: WatchNavigationDetails?
  /// The panel's.
  let state: WatchOutingState

  var body: some View {
    // The dimmed screen is drawn only on its timeline's dates, not on each change of the data.
    TimelineView(.periodic(from: navigator.startTime ?? .now, by: interval)) { context in
      VStack(spacing: 10) {
        if navigator.phase == .navigating {
          step
          Spacer(minLength: 0)
          summary(now: context.date)
        } else {
          Spacer(minLength: 0)
          summary(now: context.date)
          Spacer(minLength: 0)
        }
      }
    }
    .padding(.horizontal, 12)
    // Below the clock.
    .padding(.top, 44)
    .padding(.bottom, 12)
    .frame(maxWidth: .infinity, maxHeight: .infinity)
    .background(.black)
  }

  /// Seconds between the dates of the dimmed screen (our choice; watchOS draws it at most each second during a
  /// workout): each second when the next turn is near or the guidance tells a state, so that they show at once;
  /// otherwise every 10 s, as the distance changes little; recording, each minute (minutes only). A new interval
  /// takes effect with the next date.
  private var interval: TimeInterval {
    guard navigator.phase == .navigating else { return 60 }
    let isNear = details?.distanceToTurn.map { WatchPosition.isTurnNear($0.meters) } ?? false
    let tellsState = navigator.isRerouting || navigator.isRouteStarted || navigator.reached != nil
      || navigator.askedStop != nil || navigator.isWrongWay || navigator.isPositionLost || details?.distanceToRoute != nil
    return isNear || tellsState ? 1 : 10
  }

  /// As the panel at the top of the map, without the arrow back to the route: the compass is off.
  @ViewBuilder private var step: some View {
    if navigator.isRerouting, navigator.askedStop == nil {
      state(L("watch_rerouting"), "arrow.triangle.2.circlepath", palette.accent)
    } else if navigator.isPositionLost {
      state(L("watch_waiting_for_gps"), "location.slash.fill", palette.accent)
    } else if navigator.isRouteStarted {
      state(L("watch_route_start"), "flag.fill", palette.good)
    } else if let reached = navigator.reached {
      state(L(reached.rawValue), "checkmark.circle.fill", palette.good)
    } else if let asked = navigator.askedStop {
      // The distance on its own line: the words take two on a small watch.
      state("\(navigator.skipLabel ?? "")\n\(WatchDistance(value: asked.meters, unit: .meters).formatted)", "forward.end.fill",
            palette.accent)
    } else if navigator.isWrongWay {
      state(L("watch_turn_around"), "arrow.uturn.backward", palette.accent)
    } else if let details, let distance = details.distanceToRoute {
      state("\(L("watch_off_route")) • \(distance.formatted)", "exclamationmark.triangle.fill", palette.danger)
    } else if let details, let distance = details.distanceToTurn {
      HStack(spacing: 10) {
        Image(systemName: details.turn.systemImage)
          .font(.system(size: 40, weight: .semibold))
          .foregroundStyle(palette.good)
          .overlay(alignment: .bottomTrailing) {
            if let exit = details.roundaboutExit {
              Text("\(exit)")
                .font(.system(size: 13, weight: .bold))
                .offset(x: 5, y: 5)
            }
          }
          .told(details.turn.words(roundaboutExit: details.roundaboutExit))
        VStack(alignment: .leading, spacing: 0) {
          Text(distance.formatted)
            .font(.system(.title, design: .rounded).weight(.semibold))
          if let street = details.nextStreet {
            Text(street)
              .font(.footnote)
              .foregroundStyle(.secondary)
          }
        }
        .lineLimit(1)
        .minimumScaleFactor(0.6)
        Spacer(minLength: 0)
      }
    }
  }

  private func state(_ text: String, _ image: String, _ color: Color) -> some View {
    HStack(spacing: 8) {
      Image(systemName: image)
        .font(.title2)
        .accessibilityHidden(true)
      Text(text)
        .font(.headline)
        .accessibilityLabel(text.signsInWords)
        .lineLimit(3)
        .minimumScaleFactor(0.7)
      Spacer(minLength: 0)
    }
    .foregroundStyle(color)
  }

  private var toStart: some View {
    Text(navigator.toStartTitle)
      .foregroundStyle(palette.good)
  }

  /// Navigating, what is left: minutes and distance (to the start on the approach); recording, the minutes and
  /// the distance so far. Minutes only: nothing changes each second.
  private func summary(now: Date) -> some View {
    // The sign above, not beside: a long way left takes the whole width of a small watch.
    VStack(spacing: 4) {
      // Navigating, the lost position is told in the turn's place.
      if state != .current, navigator.phase != .navigating || !navigator.isPositionLost {
        OutingStateSign(state: state, size: 20)
      }
      if navigator.phase == .navigating, let details {
        // One text: too long, it gets smaller as a whole.
        let parts = [
          details.remainingTimeSeconds.map { Text(Duration.seconds($0).formattedForRoute) },
          details.remainingDistance.map { Text($0.formatted).foregroundStyle(.secondary) },
        ].compactMap { $0 }
        let left = parts.dropFirst().reduce(parts.first ?? Text(verbatim: "")) { Text("\($0) \($1)") }
        // The time whole on a small watch: the flag gives way, the words of the way to the start go above.
        ViewThatFits(in: .horizontal) {
          HStack(spacing: 6) {
            if details.toStart == true {
              toStart
            } else {
              Image(systemName: "flag.checkered")
            }
            left
          }
          VStack(spacing: 2) {
            if details.toStart == true {
              toStart
            }
            left
          }
        }
      } else if navigator.startTime != nil {
        HStack(spacing: 8) {
          Text(Duration.seconds(navigator.elapsedSeconds(at: now)).formattedForRoute)
            .foregroundStyle(palette.pause)
          Text(WatchDistance(value: navigator.traveledDistance, unit: .meters).formatted)
            .foregroundStyle(.secondary)
        }
      }
    }
    .font(.system(.title3, design: .rounded).weight(.semibold))
    .lineLimit(1)
    .minimumScaleFactor(0.7)
  }
}
