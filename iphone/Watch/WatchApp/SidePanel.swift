import SwiftUI
import WatchKit

/// The panel on the left of the map during an outing, in every view: what it shows is the core's choice
/// (wearable::screen::SidePanel), one for both watches; here it is drawn. A tap opens the menu, a swipe the workout's
/// pages.
struct SidePanel: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var workout: WorkoutSession
  let panel: WatchSidePanel
  /// The turn's sign.
  let details: WatchNavigationDetails?
  /// In points.
  let width: CGFloat
  /// A card with its buttons lies over the lower part: the numbers there make way, the turn stays seen.
  let isLowerCovered: Bool
  /// Double Tap opens the pages.
  let isMain: Bool
  let onOpenMenu: () -> Void
  /// None without a workout on the watch.
  let onOpenPages: (() -> Void)?

  /// The sizes are of the narrowest panel (side_panel.hpp), all larger alike with the screen: the core leaves out what
  /// has no room, so no number is ever drawn smaller to fit.
  private static let baseWidth: CGFloat = 61.5
  private static let swipe: CGFloat = 20
  /// Of the screen's height, down to under the clock: the system puts it over the panel's top once no button is there.
  private static let clockShare: CGFloat = 0.125

  private var scale: CGFloat { width / Self.baseWidth }

  var body: some View {
    Button(action: onOpenMenu) {
      VStack(spacing: 4 * scale) {
        top
          .frame(height: 16 * scale)
        Spacer(minLength: 0)
        if let turn = panel.turn {
          turnSign(turn)
        }
        Group {
          mainNumber
          if let accent = panel.accentField {
            accentLine(accent)
          }
        }
        .opacity(isLowerCovered ? 0 : 1)
        .accessibilityHidden(isLowerCovered)
        Spacer(minLength: 0)
      }
      .lineLimit(1)
      .padding(.top, Self.clockShare * WKInterfaceDevice.current().screenBounds.height)
      .frame(maxHeight: .infinity)
      .frame(width: width - edgeWidth)
      .padding(.trailing, edgeWidth)
      .background(palette.panel)
      .overlay(alignment: .trailing) { edge }
      .contentShape(Rectangle())
    }
    .buttonStyle(.plain)
    // Before the button's tap: a swipe is not one.
    .highPriorityGesture(DragGesture(minimumDistance: Self.swipe / 2).onEnded { value in
      if hypot(value.translation.width, value.translation.height) > Self.swipe {
        onOpenPages?()
      }
    })
    // Under it, for Double Tap and VoiceOver: the pages have no button to touch.
    .background {
      if let onOpenPages {
        Button(action: onOpenPages) { Color.clear }
          .buttonStyle(.plain)
          .mainAction(isMain)
          .accessibilityLabel(L("watch_workout"))
      }
    }
  }

  private var edgeWidth: CGFloat { 3 * scale }

  /// The line at the edge is the progress along the route, from the bottom up.
  private var edge: some View {
    palette.panelEdge
      .overlay(alignment: .bottom) {
        GeometryReader { geometry in
          let height = geometry.size.height * (panel.progress?.doubleValue ?? 0)
          palette.route
            .frame(height: height)
            .offset(y: geometry.size.height - height)
        }
      }
      .frame(width: edgeWidth)
      .accessibilityHidden(true)
  }

  /// The heart rate, or why the numbers are not of now.
  @ViewBuilder private var top: some View {
    switch panel.state {
    case .positionLost:
      stateSign("location.slash.fill", palette.accent, "watch_waiting_for_gps")
    case .paused:
      stateSign("pause.fill", palette.pause, "watch_paused")
    case .autoPaused:
      stateSign("pause.circle", palette.pause, "watch_auto_pause")
    default:
      if let heartRate = panel.heartRate?.doubleValue {
        HStack(spacing: 2 * scale) {
          Image(systemName: "heart.fill")
            .font(.system(size: 9 * scale))
            .foregroundStyle(workout.color(ofHeartRate: heartRate) ?? palette.heart)
          Text("\(Int(heartRate.rounded()))")
            .font(digits(13, .semibold))
            .foregroundStyle(palette.primaryText)
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("\(L("watch_heart_rate")) \(Int(heartRate.rounded()))")
      } else {
        Color.clear
      }
    }
  }

  private func stateSign(_ image: String, _ color: Color, _ key: String) -> some View {
    Image(systemName: image)
      .font(.system(size: 14 * scale, weight: .bold))
      .foregroundStyle(color)
      .accessibilityLabel(L(key))
  }

  private func turnSign(_ turn: WatchPanelTurn) -> some View {
    VStack(spacing: 0) {
      Image(systemName: (details?.turn ?? .none).systemImage)
        .font(.system(size: 26 * scale, weight: .heavy))
        .foregroundStyle(palette.turnArrow)
        .overlay(alignment: .bottomTrailing) {
          if let exit = details?.roundaboutExit {
            Text("\(exit)")
              .font(digits(12, .heavy))
              .foregroundStyle(palette.primaryText)
              .offset(x: 7 * scale, y: 3 * scale)
          }
        }
        .frame(height: 29 * scale)
      PanelValue(distance: turn.meters).line(font: digits(15, .heavy), unitFont: digits(12, .bold), spacing: 2 * scale)
        .foregroundStyle(palette.primaryText)
        .frame(height: 18 * scale)
    }
    .frame(width: width - edgeWidth - 4 * scale)
    // Near, or just told: it stands out without moving anything.
    .background(turn.isEmphasised ? palette.turnSurface : .clear, in: RoundedRectangle(cornerRadius: 9 * scale))
  }

  private var mainNumber: some View {
    let field = panel.mainField
    let value = PanelValue(field)
    return VStack(spacing: 0) {
      Text(value.number)
        .font(digits(27, .heavy))
        .foregroundStyle(isToStart(field) ? palette.approach : palette.primaryText)
        .opacity(panel.isMainDimmed ? 0.5 : 1)
        .fixedSize()
        .frame(height: 28 * scale)
      HStack(spacing: 3 * scale) {
        if isToStart(field) {
          Image(systemName: "flag.fill")
            .foregroundStyle(palette.approach)
        }
        Text(value.unit)
          .foregroundStyle(palette.secondaryText)
          .minimumScaleFactor(0.7)
      }
      .font(.system(size: 11 * scale, weight: .semibold, design: .rounded))
      .frame(height: 13 * scale)
    }
    .accessibilityElement(children: .ignore)
    .accessibilityLabel("\(title(of: field)), \(value.number) \(value.unit)")
  }

  private func accentLine(_ field: WatchPanelField) -> some View {
    let value = PanelValue(field)
    let isStart = isToStart(field)
    return VStack(spacing: 0) {
      Image(systemName: isStart ? "flag.fill" : field.metric.panelImage)
        .font(.system(size: 12 * scale, weight: .heavy))
        .frame(height: 14 * scale)
      value.line(font: digits(15, .bold), unitFont: digits(12, .bold), spacing: 2 * scale)
        .frame(height: 18 * scale)
    }
    .foregroundStyle(isStart ? palette.approach : palette.accent)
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

/// A number of the panel and its unit, apart: they are drawn in two sizes.
private struct PanelValue {
  let number: String
  var unit = ""

  init(number: String) {
    self.number = number
  }

  init(distance meters: Double) {
    // The core's text ends with its unit, after a space of one kind or another.
    let text = MWMWatchMap.formattedDistance(meters)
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
    let speed = Measurement(value: metersPerSecond, unit: UnitSpeed.metersPerSecond)
      .converted(to: MapModel.isImperial ? .milesPerHour : .kilometersPerHour).value
    // Tenths while there is room for them, as the distances.
    number = speed.formatted(.number.precision(.fractionLength(speed < 9.95 ? 1 : 0)))
  }

  init(ascent meters: Double) {
    let height = Measurement(value: meters, unit: UnitLength.meters).converted(to: MapModel.isImperial ? .feet : .meters)
    // Four digits have no room for a separator.
    number = height.value.formatted(.number.precision(.fractionLength(0)).grouping(.never))
    let formatter = MeasurementFormatter()
    formatter.unitStyle = .medium
    unit = formatter.string(from: height.unit)
  }

  init(_ field: WatchPanelField) {
    let value = field.value?.doubleValue
    switch (field.metric, value) {
    case (.currentSpeed, _):
      self.init(speed: value)
    case (.ascent, let value?), (.remainingAscent, let value?):
      self.init(ascent: value)
    case (.arrival, let value?):
      self.init(number: Date.now.addingTimeInterval(value)
        .formatted(.dateTime.hour(.defaultDigits(amPM: .omitted)).minute()))
    case (_, let value?):
      self.init(distance: value)
    default:
      self.init(number: "–")
    }
  }

  /// In one line; the unit goes where a long number leaves it no room.
  func line(font: Font, unitFont: Font, spacing: CGFloat) -> some View {
    ViewThatFits(in: .horizontal) {
      HStack(alignment: .firstTextBaseline, spacing: spacing) {
        Text(number).font(font)
        if !unit.isEmpty {
          Text(unit).font(unitFont)
        }
      }
      Text(number).font(font).fixedSize()
    }
  }
}

private extension WatchMetric {
  /// In the accent line.
  var panelImage: String {
    switch self {
    case .ascent, .remainingAscent: "arrow.up"
    case .remainingDistance: "flag.checkered"
    case .arrival: "clock.fill"
    default: "point.topleft.down.to.point.bottomright.curvepath"
    }
  }
}

@MainActor
extension WatchSidePanel {
  /// Of the outing now: a recording or a route followed, on the watch or, `isPhone`, by the iPhone; nil without one.
  /// `details` are of that route.
  static func of(navigator: Navigator, heartRate: Double?, phone: PhoneLink,
                 details: WatchNavigationDetails?, isPhone: Bool) -> WatchSidePanel? {
    let followsPhone = isPhone && details != nil
    let isNavigating = navigator.phase == .navigating
    guard isNavigating || navigator.activity != nil || followsPhone else { return nil }
    let input = WatchSidePanelInput()
    input.screenSize = WKInterfaceDevice.current().screenBounds.size
    input.isRecording = navigator.activity != nil
    let isBicycle = phone.routeState.watchType == .bicycle
    input.kind = navigator.activity == nil && followsPhone ? (isBicycle ? .ride : .walk) : navigator.workoutKind
    input.heartRate = heartRate.map(NSNumber.init)
    input.metersDone = NSNumber(value: navigator.traveledDistance)
    input.ascent = navigator.climbs.map { NSNumber(value: $0.ascent) }
    input.speed = navigator.currentSpeed.map(NSNumber.init)
    // Also the first seconds of a lost signal, and Continue's wait for the first position.
    input.isPositionLost = navigator.isPositionLost || navigator.isPauseProvisional || navigator.isWaitingToResume
    input.isPausedByUser = navigator.pause == .byUser
    input.isAutoPaused = navigator.pause == .byItself
    guard isNavigating || followsPhone else { return WatchSidePanel(input) }
    let route = WatchFollowedRoute()
    if let turnMeters = details?.distanceToTurn?.meters {
      route.metersToTurn = NSNumber(value: turnMeters)
      // The phone's turn by the same rule, by its distance and way of travel only, as on Wear OS.
      route.isTurnDue = followsPhone
        ? WatchPosition.isTurnPanelDue(metersToTurn: turnMeters, bicycle: isBicycle, secondsSinceTold: -1)
        : navigator.isTurnPanelDue
    }
    route.isOffRoute = details?.distanceToRoute != nil
    route.isWrongWay = navigator.isWrongWay
    route.isOnApproach = details?.toStart == true
    route.metersLeft = details?.remainingDistance.map { NSNumber(value: $0.meters) }
    route.ascentLeft = details?.remainingAscent.map { NSNumber(value: $0) }
    route.arrivalSeconds = navigator.shownArrivalSeconds(phone: details).map(NSNumber.init)
    route.completion = details?.completion.map(NSNumber.init)
    input.route = route
    return WatchSidePanel(input)
  }
}
