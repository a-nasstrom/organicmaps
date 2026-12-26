import SwiftUI

@MainActor
extension AppModel {
  /// A walk, a ride or a route followed on the watch, with no other route planned meanwhile.
  var isOnOuting: Bool {
    navigator.phase == .navigating || (navigator.phase == .idle && navigator.activity != nil)
  }

  /// The core's rule: during an outing a point is chosen from the menu only.
  var mayMapTapOpenCard: Bool {
    WatchPosition.mayMapTapOpenCard(isOnOuting: isOnOuting)
  }

  /// Of the route on the watch, or of the phone's navigation.
  var navigationDetails: WatchNavigationDetails? {
    if showsPhoneRoute {
      return phone.details
    }
    return navigator.phase == .idle || navigator.isStartingAtOnce ? nil : navigator.details
  }

  /// The phone's also while the watch builds its route to follow it at once: they do not freeze.
  var showsPhoneRoute: Bool {
    isShowingPhoneRoute && (navigator.phase == .idle || navigator.isStartingAtOnce)
  }

  /// The one to tell now of what waits, the core's choice (wearable::screen::GetNotice). `isTurnShown`: it is beside the
  /// panel and gives way to its turn.
  func notice(beside panel: WatchSidePanel?, isTurnShown: Bool = true, isRouteNotRestored: Bool = false) -> WatchNotice {
    let states: [(WatchNotice, Bool)] = [
      (.routeNotRestored, isRouteNotRestored),
      (.rerouting, navigator.isRerouting),
      (.positionLost, panel?.isPositionLostTold == true),
      (.wrongWay, navigator.isWrongWay),
      (.offRoute, navigationDetails?.distanceToRoute != nil),
      (.routeStart, navigator.isRouteStarted),
      (.stopReached, navigator.reached != nil),
      (.pointReached, isPointReached),
      (.lap, navigator.lapNotice != nil),
      (.mark, navigator.markNotice != nil),
      (.daylight, navigator.daylightNotice != nil),
      (.placeAhead, navigator.nearAhead != nil),
    ]
    return WatchSidePanel.notice(waiting: states.filter(\.1).map { NSNumber(value: $0.0.rawValue) },
                                 turn: isTurnShown ? panel?.turn : nil)
  }
}

/// Where a notice is told, one of them seen at a time.
enum NoticeScreen {
  case map
  case cards
}

/// Tells the core what the user sees told (Navigator.onNotice).
private struct SeenNotice: ViewModifier {
  @EnvironmentObject private var navigator: Navigator
  @Environment(\.scenePhase) private var scenePhase
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  let notice: WatchNotice
  let screen: NoticeScreen
  let isOnTop: Bool

  func body(content: Content) -> some View {
    // Not with the wrist down, when neither the map nor the cards are drawn.
    let isSeen = isOnTop && scenePhase == .active && !isLuminanceReduced
    content.onChange(of: isSeen ? notice : nil, initial: true) { _, seen in
      navigator.onNotice(seen, on: screen)
    }
  }
}

extension View {
  /// `isOnTop`: no other screen of the app is over it.
  func seenNotice(_ notice: WatchNotice, on screen: NoticeScreen, isOnTop: Bool) -> some View {
    modifier(SeenNotice(notice: notice, screen: screen, isOnTop: isOnTop))
  }
}

extension EnvironmentValues {
  /// Above the cards, which a notice must leave their room.
  @Entry var isNoticeOneLine = false
}

/// A notice of the guidance or of the outing: over the map's part and above the cards.
struct NoticePanel: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var navigator: Navigator
  let notice: WatchNotice

  var body: some View {
    switch notice {
    case .routeNotRestored:
      // Continue of a navigation whose route could not be read back: a recording now, told once.
      StatusPanel(text: L("watch_route_not_restored"), systemImage: "exclamationmark.triangle.fill",
                  color: palette.warningSurface)
    case .rerouting:
      StatusPanel(text: L("watch_rerouting"), systemImage: nil, color: palette.warningSurface)
    case .positionLost:
      // A mark dropped meanwhile waits for the position too.
      StatusPanel(text: navigator.waitingMark.map(waitingText) ?? L("watch_waiting_for_gps"), systemImage: nil,
                  color: palette.warningSurface, isWrapped: navigator.waitingMark != nil)
    case .wrongWay:
      StatusPanel(text: L("watch_turn_around"), systemImage: "arrow.uturn.backward", color: palette.warningSurface)
    case .offRoute:
      // Off the route the next turn is not the one to take: the way back instead, an arrow to the point of the route
      // ahead to rejoin it as the compass shows the north.
      let course = navigator.rejoinCourse
      StatusPanel(text: L("watch_off_route"),
                  systemImage: course == nil ? "exclamationmark.triangle.fill" : "location.north.fill",
                  color: palette.dangerSurface, imageRotation: course.map { $0 + model.northOnScreen } ?? 0,
                  value: app.navigationDetails?.distanceToRoute?.formatted)
    case .routeStart:
      StatusPanel(text: L("watch_route_start"), systemImage: "flag.fill", color: palette.goodSurface)
    case .stopReached:
      if let reached = navigator.reached {
        StatusPanel(text: L(reached.rawValue), systemImage: "checkmark.circle.fill", color: palette.goodSurface)
      }
    case .pointReached:
      StatusPanel(text: L("watch_point_reached"), systemImage: "checkmark.circle.fill", color: palette.goodSurface)
    case .lap:
      // A lap ended: its number and moving time, a few seconds.
      if let lap = navigator.lapNotice {
        // Dark, not of the laps' yellow: Pause is yellow too.
        let time = Duration.seconds(lap.seconds)
          .formatted(.time(pattern: lap.seconds >= 3600 ? .hourMinuteSecond : .minuteSecond))
        StatusPanel(text: "\(L("watch_lap")) \(lap.number)", systemImage: "flag.2.crossed.fill",
                    color: palette.noticeSurface, imageColor: palette.pause, value: time)
      }
    case .mark:
      // The one dropped, or the one already at this spot.
      if let mark = navigator.markNotice {
        let isWaiting = navigator.waitingMark == mark
        StatusPanel(text: isWaiting ? waitingText(ofMark: mark) : "\(L("watch_mark")) \(mark)",
                    systemImage: "mappin", color: palette.noticeSurface, imageColor: palette.accent,
                    isWrapped: isWaiting)
      }
    case .daylight:
      // The finish after the sunset, newly: a few seconds.
      if let warning = navigator.daylightNotice {
        StatusPanel(text: warning.text, systemImage: "sun.horizon.fill",
                    color: warning.isDark ? palette.dangerSurface : palette.warningSurface,
                    isWrapped: true, shorterText: warning.words)
      }
    case .placeAhead:
      // A place ahead is near, a few seconds.
      if let point = navigator.nearAhead {
        StatusPanel(text: point.title(stopName: nil), systemImage: point.kind.image,
                    color: point.kind == .water ? palette.waterSurface : point.kind.color)
      }
    default:
      EmptyView()
    }
  }

  private func waitingText(ofMark number: Int) -> String {
    String(format: L("watch_mark_waiting_for_gps"), number)
  }
}

/// A notice (WatchNotice): off the route, recalculating.
struct StatusPanel: View {
  @Environment(\.palette) private var palette
  @Environment(\.isNoticeOneLine) private var isOneLine
  @Environment(\.layoutDirection) private var layoutDirection
  let text: String
  let systemImage: String?
  let color: Color
  /// The text's without its own.
  var imageColor: Color?
  /// Turns the image, degrees clockwise: an arrow pointing a way.
  var imageRotation: Double = 0
  /// A number after the text, never running with it nor cut (V-45): the distance back to the route.
  var value: String?
  /// A sentence, too long for one line beside the side panel: in two instead of the sign, whose meaning it says.
  var isWrapped = false
  /// Where the whole does not fit.
  var shorterText: String?

  private static let font = UIFont.systemFont(ofSize: 13, weight: .semibold)
  private static let smallFont = font.withSize(font.pointSize * 0.7)
  private var texts: [String] { [text, shorterText].compactMap { $0 } }

  var body: some View {
    Group {
      if isOneLine {
        HStack(spacing: 6) {
          sign
          if shorterText == nil {
            MarqueeText(text: text, fitScale: 0.75)
          } else {
            RowText(texts, font: Self.font, lineLimits: [1])
          }
          number
        }
        .frame(height: 24)
      } else {
        // Beside the side panel one line seldom has room for all: the text has the second one for itself.
        ViewThatFits(in: .horizontal) {
          HStack(spacing: 6) {
            sign
            Text(text)
              .lineLimit(1)
            number
            Spacer(minLength: 0)
          }
          .frame(height: 28)
          // The number stays with the sign; without one a text too long under the sign has both lines.
          if !isWrapped {
            VStack(alignment: .leading, spacing: 1) {
              HStack(spacing: 6) {
                sign
                number
              }
              MarqueeText(text: text, fitScale: 0.7)
            }
            .frame(idealWidth: value == nil ? RowTextFit.width(of: text, font: Self.smallFont, maxLines: 1) : 0)
            .frame(height: 40)
          }
          RowText(texts, font: Self.font)
            .frame(height: 40)
        }
      }
    }
    .font(Font(Self.font as CTFont))
    .foregroundStyle(palette.noticeText)
    .padding(.horizontal, isOneLine ? 8 : 5)
    .background(color, in: shape)
    .overlay {
      // The dark one melts into a dark map and into the cards.
      if color == palette.noticeSurface {
        shape.strokeBorder(palette.panelEdge, lineWidth: 1)
      }
    }
    // A tap on it is of the notice, not of the map under it, where it dropped a pin.
    .onTapGesture {}
    // One element of the text: hidden, the symbol was still read by its own name ("Location North") before it.
    .accessibilityElement(children: .ignore)
    .accessibilityLabel([text, value].compactMap { $0 }.joined(separator: ", "))
  }

  private var shape: RoundedRectangle {
    RoundedRectangle(cornerRadius: 12)
  }

  @ViewBuilder private var sign: some View {
    if let systemImage {
      Image(systemName: systemImage)
        .rotationEffect(.degrees(imageRotation))
        // A way on the map is not mirrored right to left, a sign of its own is.
        .environment(\.layoutDirection, imageRotation == 0 ? layoutDirection : .leftToRight)
        .foregroundStyle(imageColor ?? palette.noticeText)
    } else {
      ProgressView()
        .frame(width: 16, height: 16)
    }
  }

  @ViewBuilder private var number: some View {
    if let value {
      Text(value)
        .font(.system(size: 15, weight: .bold, design: .rounded).monospacedDigit())
        .lineLimit(1)
        .fixedSize()
    }
  }
}

/// The finish close to the sunset (within the estimate's margin), after it or in the dark: its words.
struct DaylightWarning: Equatable {
  let light: WatchArrivalLight
  let sunset: Date?

  var words: String {
    switch light {
    case .afterDark: L("watch_arrival_after_dark")
    case .nearSunset: L("watch_arrival_near_sunset")
    default: L("watch_arrival_after_sunset")
    }
  }

  var text: String {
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
      RowText(text, style: .headline, alignment: .center)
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
