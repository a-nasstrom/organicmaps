import SwiftUI
import WatchKit

/// The panel on the left of the map during an outing, in every view: what it shows is the core's choice
/// (wearable::screen::SidePanel), one for both watches; here it is drawn. A tap and a swipe open the outing's
/// cards: the handle at its bottom tells so. Along the phone's route, which has none here, a tap opens the menu.
struct SidePanel: View {
  @Environment(\.palette) private var palette
  let panel: WatchSidePanel
  /// The turn's sign.
  let details: WatchNavigationDetails?
  /// In points.
  let width: CGFloat
  /// A card with its buttons lies over the lower part: the numbers there make way, the turn stays seen.
  let isLowerCovered: Bool
  /// A workout on the watch: a swipe and Double Tap open its cards too.
  let hasCards: Bool
  /// Double Tap is the panel's.
  let isMain: Bool
  let onOpen: () -> Void

  /// The sizes are of the narrowest panel (side_panel.hpp), all larger alike with the screen: the core leaves out what
  /// has no room, so the large number is never drawn smaller to fit.
  private static let baseWidth: CGFloat = 61.5
  /// Above the first row, of the screen's height: it clears the roundest corner. The clock is in the middle of the map's
  /// side of the screen (MapScreen keeps it there), not over the panel.
  private static let topShare: CGFloat = 0.07
  /// What a row keeps free on its left, from the screen's side, and on its right, from the line: of the screen's width.
  private static let sideGap: CGFloat = 0.05
  private static let edgeGap: CGFloat = 0.04
  /// Under the last row: there it clears the roundest corner (57 points on the Ultra 3).
  private static let cornerGap: CGFloat = 24

  private static let edgeWidth: CGFloat = 1.5

  private var scale: CGFloat { width / Self.baseWidth }
  private var screen: CGSize { WKInterfaceDevice.current().screenBounds.size }

  var body: some View {
    Button(action: onOpen) {
      VStack(spacing: 0) {
        top
          .frame(height: 15 * scale)
        Spacer(minLength: 2 * scale)
        if let turn = panel.turn {
          turnSign(turn)
          gap
        } else if let meters = panel.metersToRoute?.doubleValue {
          offRouteSign(meters)
          gap
        }
        Group {
          mainNumber
          if !panel.lines.isEmpty {
            gap
            lines
          }
        }
        .opacity(isLowerCovered ? 0 : 1)
        .accessibilityHidden(isLowerCovered)
        Spacer(minLength: Self.cornerGap * scale)
      }
      .lineLimit(1)
      // Each row is in the middle of what the gaps leave.
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .padding(.top, Self.topShare * screen.height)
      .padding(.leading, Self.sideGap * screen.width)
      .padding(.trailing, Self.edgeGap * screen.width + Self.edgeWidth)
      .frame(width: width)
      .background(palette.panel)
      .overlay(alignment: .bottom) {
        if hasCards {
          handle
        }
      }
      .overlay(alignment: .trailing) { edge }
      .contentShape(Rectangle())
    }
    .opensCards(hasCards: hasCards, isMain: isMain, onOpen: onOpen)
  }

  /// In the room under the last row, off the round corner.
  private var handle: some View {
    Image(systemName: "chevron.compact.up")
      .font(.system(size: 13 * scale, weight: .bold))
      .foregroundStyle(palette.secondaryText)
      .frame(height: 8 * scale)
      .padding(.bottom, 10 * scale)
      .padding(.leading, Self.sideGap * screen.width)
      .accessibilityHidden(true)
  }

  /// Between the groups goes what height is free, up to a limit: with few of them they stay together.
  private var gap: some View {
    Spacer(minLength: 4 * scale)
      .frame(maxHeight: 10 * scale)
  }

  /// The one thin line between the panel and the map; the way done fills it from the bottom, brighter.
  private var edge: some View {
    palette.panelEdge
      .overlay(alignment: .bottom) {
        GeometryReader { geometry in
          let height = geometry.size.height * (panel.progress?.doubleValue ?? 0)
          palette.progressDone
            .frame(height: height)
            .offset(y: geometry.size.height - height)
        }
      }
      .frame(width: Self.edgeWidth)
      .accessibilityHidden(true)
  }

  /// The heart rate, or why the numbers are not of now.
  @ViewBuilder private var top: some View {
    if panel.state != .current {
      OutingStateSign(state: panel.state, size: 14 * scale)
    } else if let heartRate = panel.heartRate?.doubleValue {
      HStack(spacing: 2 * scale) {
        Image(systemName: "heart.fill")
          .font(.system(size: 9 * scale))
          .foregroundStyle(panel.heartZone.map { HeartRateZones.color(ofZone: $0.intValue) } ?? palette.heart)
        Text("\(Int(heartRate.rounded()))")
          .font(digits(13, .semibold))
          .foregroundStyle(palette.primaryText)
      }
      .told(Spoken.heartRate(heartRate))
    } else {
      Color.clear
    }
  }

  /// Near, or just told, the arrow and its distance are larger and at full strength; the place they take is one, so
  /// that nothing moves.
  private func turnSign(_ turn: WatchPanelTurn) -> some View {
    VStack(spacing: 2 * scale) {
      TurnGlyph(turn: details?.turn ?? .none, roundaboutExit: details?.roundaboutExit,
                size: (turn.isEmphasised ? 33 : 27) * scale)
        .foregroundStyle(palette.turnArrow)
        .frame(height: 33 * scale)
        .told((details?.turn ?? .none).words(roundaboutExit: details?.roundaboutExit))
      PanelValue(distance: turn.meters)
        .line(font: digits(turn.isEmphasised ? 15 : 13, .bold), unitFont: digits(turn.isEmphasised ? 13 : 11, .bold))
        .foregroundStyle(palette.primaryText)
        .frame(height: 14 * scale)
        .opacity(turn.isDistanceShown ? 1 : 0)
        .accessibilityHidden(!turn.isDistanceShown)
    }
    .opacity(turn.isEmphasised ? 1 : 0.8)
  }

  /// In the turn's place, of its size when not near: the route is this far.
  private func offRouteSign(_ meters: Double) -> some View {
    VStack(spacing: 2 * scale) {
      Image(systemName: "exclamationmark.triangle.fill")
        .font(.system(size: 23 * scale, weight: .semibold))
        .foregroundStyle(palette.danger)
        .frame(height: 33 * scale)
        .accessibilityLabel(L("watch_off_route"))
      PanelValue(distance: meters)
        .line(font: digits(13, .bold), unitFont: digits(11, .bold))
        .foregroundStyle(palette.primaryText)
        .frame(height: 14 * scale)
    }
  }

  private var mainNumber: some View {
    let field = panel.mainField
    let value = PanelValue(field)
    // At the font's own width, never squeezed. A distance has the size of its three digits all the way. A speed has two
    // digits, or a decimal below 10, which is as wide at a smaller size; only from 100 on it is as a distance.
    let isShort = field.metric == .averageSpeed && (value.number.count < 3 || !value.number.allSatisfy(\.isNumber))
    let size: CGFloat = !isShort ? 22 : value.number.count < 3 ? 33 : 27
    return VStack(spacing: 2 * scale) {
      Text(value.number)
        .font(digits(size, .heavy))
        .foregroundStyle(isToStart(field) ? palette.approach : palette.primaryText)
        .opacity(panel.state == .current ? 1 : 0.5)
        .fixedSize()
        .frame(height: (isShort ? 26 : 18) * scale)
      HStack(spacing: 3 * scale) {
        if isToStart(field) {
          Image(systemName: "flag.fill")
            .foregroundStyle(palette.approach)
        }
        Text(value.unit)
          .foregroundStyle(palette.secondaryText)
          .minimumScaleFactor(0.7)
      }
      .font(.system(size: 10 * scale, weight: .semibold, design: .rounded))
      .frame(height: 10 * scale)
    }
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("\(title(of: field)), \(value.number) \(value.unit)")
  }

  /// Under the large number, warm: one number under its symbol, two each beside its own.
  @ViewBuilder private var lines: some View {
    if panel.lines.count == 1 {
      VStack(spacing: 2 * scale) {
        lineSign(panel.lines[0], size: 13)
          .frame(height: 13 * scale)
        lineValue(panel.lines[0], size: 14)
          .frame(height: 14 * scale)
      }
    } else {
      VStack(spacing: 3 * scale) {
        ForEach(panel.lines, id: \.metric) { field in
          HStack(spacing: 2 * scale) {
            lineSign(field, size: 9)
            lineValue(field, size: 11)
          }
          .frame(height: 13 * scale)
        }
      }
    }
  }

  private func lineSign(_ field: WatchPanelField, size: CGFloat) -> some View {
    Group {
      if field.metric == .remainingDistance, !isToStart(field) {
        TurnGlyph(turn: .destination, size: size * scale)
      } else {
        Image(systemName: isToStart(field) ? "flag.fill" : field.metric.panelImage)
          .font(.system(size: (size - 1) * scale, weight: .heavy))
      }
    }
    .foregroundStyle(isToStart(field) ? palette.approach : palette.accent)
    .accessibilityHidden(true)
  }

  private func lineValue(_ field: WatchPanelField, size: CGFloat) -> some View {
    let value = PanelValue(field)
    return value.line(font: digits(size, .bold), unitFont: digits(size - 2, .bold))
      .foregroundStyle(isToStart(field) ? palette.approach : palette.accent)
      .accessibilityElement(children: .ignore)
      .accessibilityLabel("\(title(of: field)), \(value.number) \(value.unit)")
  }

  /// On the approach the distance left is to the route's start: told by the start's flag and its color.
  private func isToStart(_ field: WatchPanelField) -> Bool {
    panel.isToStart && field.metric == .remainingDistance
  }

  private func title(of field: WatchPanelField) -> String {
    isToStart(field) ? L("watch_to_start") : field.metric.title
  }

  private func digits(_ size: CGFloat, _ weight: Font.Weight) -> Font {
    .system(size: size * scale, weight: weight, design: .rounded).monospacedDigit()
  }
}

extension View {
  /// The panel's button, in both its forms: a swipe over it and Double Tap open the outing's cards as a tap does.
  func opensCards(hasCards: Bool, isMain: Bool, onOpen: @escaping () -> Void) -> some View {
    let swipe: CGFloat = 20
    return buttonStyle(.plain)
      .accessibilityHint(L(hasCards ? "details" : "menu"))
      .mainAction(isMain && hasCards)
      // Before the button's tap: a swipe is not one.
      .highPriorityGesture(DragGesture(minimumDistance: swipe / 2).onEnded { value in
        if hasCards, hypot(value.translation.width, value.translation.height) > swipe {
          onOpen()
        }
      })
  }
}

/// Why the outing's numbers are not of now: no position, or the workout stands. Nothing when they are.
struct OutingStateSign: View {
  @Environment(\.palette) private var palette
  let state: WatchOutingState
  let size: CGFloat

  var body: some View {
    switch state {
    case .positionLost: sign("location.slash.fill", palette.accent, "watch_waiting_for_gps")
    case .paused: sign("pause.fill", palette.pause, "watch_paused")
    case .autoPaused: sign("pause.circle", palette.pause, "watch_auto_pause")
    default: EmptyView()
    }
  }

  private func sign(_ image: String, _ color: Color, _ key: String) -> some View {
    Image(systemName: image)
      .font(.system(size: size, weight: .bold))
      .foregroundStyle(color)
      .accessibilityLabel(L(key))
  }
}

/// A number of the panel and its unit, apart: they are drawn in two sizes.
struct PanelValue {
  let number: String
  var unit = ""

  init(number: String) {
    self.number = number
  }

  init(distance meters: Double) {
    self.init(text: MWMWatchMap.formattedDistance(meters))
  }

  init(ascent meters: Double) {
    self.init(text: WatchSidePanel.text(climb: meters))
  }

  /// The core's text ends with its unit, after a space of one kind or another.
  private init(text: String) {
    if let space = text.lastIndex(where: \.isWhitespace) {
      number = String(text[..<space])
      unit = String(text[text.index(after: space)...])
    } else {
      number = text
    }
  }

  init(speed metersPerSecond: Double?) {
    unit = Measurement<UnitSpeed>.speedUnit
    guard let metersPerSecond else {
      number = "–"
      return
    }
    number = WatchSidePanel.text(speed: metersPerSecond)
  }

  init(_ field: WatchPanelField) {
    let value = field.value?.doubleValue
    switch (field.metric, value) {
    case (.averageSpeed, _):
      self.init(speed: value)
    case (.ascent, let value?), (.remainingAscent, let value?):
      self.init(ascent: value)
    case (.arrival, let value?):
      let hours = Locale.current.hourCycle
      self.init(number: WatchSidePanel.text(arrival: Date.now.addingTimeInterval(value),
                                            is24Hours: hours == .zeroToTwentyThree || hours == .oneToTwentyFour))
    case (_, let value?):
      self.init(distance: value)
    default:
      self.init(number: "–")
    }
  }

  /// In one line; together smaller where a rare long one, as "1234 m", has no room.
  func line(font: Font, unitFont: Font) -> some View {
    var text = AttributedString(number)
    text.font = font
    if !unit.isEmpty {
      var end = AttributedString("\u{202F}\(unit)")
      end.font = unitFont
      text += end
    }
    return Text(text).minimumScaleFactor(0.7)
  }
}

private extension WatchMetric {
  /// In the lines under the large number.
  var panelImage: String {
    switch self {
    case .ascent, .remainingAscent: "arrow.up"
    case .arrival: "clock.fill"
    default: "point.topleft.down.to.point.bottomright.curvepath"
    }
  }
}

@MainActor
extension Navigator {
  /// As the core calls it.
  var outingPhase: WatchOutingPhase {
    switch phase {
    case .idle: .idle
    case .building: .building
    case .preview: .preview
    case .navigating: .navigating
    }
  }
}

@MainActor
extension AppModel {
  /// A trail, or outside a recording the way of a past workout, is shown with its buttons to be followed.
  var isPreviewing: Bool {
    navigator.phase == .idle && (trailPreview != nil || (wayPreview != nil && navigator.activity == nil))
  }

  /// Whether the panel is beside the map, the core's choice; `hasCard`: a card lies over the map where it is.
  func panelShow(hasCard: Bool) -> WatchPanelShow {
    WatchSidePanel.show(phase: navigator.outingPhase, isStartingAtOnce: navigator.isStartingAtOnce,
                        isRecording: navigator.activity != nil,
                        isPhoneGuiding: isShowingPhoneRoute && phone.details != nil, hasCard: hasCard)
  }

  /// Of the outing now: a recording or a route followed, on the watch or by the iPhone; nil without one.
  var sidePanel: WatchSidePanel? {
    sidePanelInput.map(WatchSidePanel.init)
  }

  /// What both forms of the panel are made of.
  var sidePanelInput: WatchSidePanelInput? {
    guard panelShow(hasCard: false) != .hidden else { return nil }
    let details = navigationDetails
    let followsPhone = showsPhoneRoute && details != nil
    let isNavigating = navigator.phase == .navigating
    let workout = navigator.workout
    let input = WatchSidePanelInput()
    input.isRecording = navigator.activity != nil
    let isBicycle = phone.routeState.watchType == .bicycle
    input.heartRate = workout.metrics.heartRate.map(NSNumber.init)
    input.maxHeartRate = workout.maxHeartRate.map(NSNumber.init)
    input.metersDone = NSNumber(value: navigator.traveledDistance)
    input.ascent = navigator.climbs.map { NSNumber(value: $0.ascent) }
    input.averageSpeed = navigator.averageSpeed(at: .now).map(NSNumber.init)
    input.isPositionLost = navigator.isPositionLost
    input.isPauseProvisional = navigator.isPauseProvisional
    input.isWaitingToResume = navigator.isWaitingToResume
    input.isPausedByUser = navigator.pause == .byUser
    input.isAutoPaused = navigator.pause == .byItself
    guard isNavigating || followsPhone else { return input }
    let route = WatchFollowedRoute()
    if let turnMeters = details?.distanceToTurn?.meters {
      route.metersToTurn = NSNumber(value: turnMeters)
      route.isTurnFinish = details?.turn == .destination
      // The phone's turn by the same rule, by its distance and way of travel only, as on Wear OS.
      route.isTurnDue = followsPhone
        ? WatchPosition.isTurnPanelDue(metersToTurn: turnMeters, bicycle: isBicycle, secondsSinceTold: -1)
        : navigator.isTurnPanelDue
    }
    route.isOffRoute = details?.distanceToRoute != nil
    // The phone tells it only once it is sure, as on Wear OS.
    route.metersToRoute = followsPhone ? nil : navigator.metersToRoute.map(NSNumber.init)
    route.isWrongWay = navigator.isWrongWay
    route.isOnApproach = details?.toStart == true
    route.metersLeft = details?.remainingDistance.map { NSNumber(value: $0.meters) }
    route.ascentLeft = details?.remainingAscent.map { NSNumber(value: $0) }
    route.arrivalSeconds = navigator.shownArrivalSeconds(phone: details).map(NSNumber.init)
    route.completion = details?.completion.map(NSNumber.init)
    input.route = route
    return input
  }
}
