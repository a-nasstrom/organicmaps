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
      (.onTrail, navigator.isOnTrail),
      (.lap, navigator.lapNotice != nil),
      (.mark, navigator.markNotice != nil),
      (.daylight, navigator.daylightNotice != nil),
      (.placeAhead, navigator.nearAhead != nil),
    ]
    return WatchSidePanel.notice(waiting: states.filter(\.1).map { NSNumber(value: $0.0.rawValue) },
                                 turn: isTurnShown ? panel?.turn : nil, isStopAsked: navigator.askedStop != nil)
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

/// Off the route: how far it is and the way to it, turning with the watch.
private struct OffRoutePanel: View {
  @Environment(\.palette) private var palette
  @ObservedObject var north: NorthOnScreen
  let course: Double?
  let distance: WatchDistance?

  var body: some View {
    StatusPanel(text: L("watch_off_route"),
                systemImage: course == nil ? "exclamationmark.triangle.fill" : "location.north.fill",
                color: palette.dangerSurface, imageRotation: course.map { $0 + north.degrees } ?? 0,
                value: distance?.formatted, widestValues: distance?.widest.map(\.formatted) ?? [])
  }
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
      OffRoutePanel(north: model.north, course: navigator.rejoinCourse,
                    distance: app.navigationDetails?.distanceToRoute)
    case .routeStart:
      StatusPanel(text: L("watch_route_start"), systemImage: "flag.fill", color: palette.goodSurface)
    case .stopReached:
      if let reached = navigator.reached {
        StatusPanel(text: L(reached.rawValue), systemImage: "checkmark.circle.fill", color: palette.goodSurface)
      }
    case .pointReached:
      StatusPanel(text: L("watch_point_reached"), systemImage: "checkmark.circle.fill", color: palette.goodSurface)
    case .onTrail:
      StatusPanel(text: L("watch_on_trail"), systemImage: "checkmark.circle.fill", color: palette.goodSurface)
    case .lap:
      // A lap ended: its number and moving time, a few seconds.
      if let lap = navigator.lapNotice {
        // Dark, not of the laps' yellow: Pause is yellow too.
        let time = Duration.seconds(lap.seconds)
          .formatted(.time(pattern: lap.seconds >= 3600 ? .hourMinuteSecond : .minuteSecond))
        StatusPanel(text: "\(L("watch_lap"))\u{00A0}\(lap.number)", systemImage: "flag.2.crossed.fill",
                    color: palette.noticeSurface, imageColor: palette.pause, value: time)
      }
    case .mark:
      // The one dropped, or the one already at this spot.
      if let mark = navigator.markNotice {
        let isWaiting = navigator.waitingMark == mark
        StatusPanel(text: isWaiting ? waitingText(ofMark: mark) : "\(L("watch_mark"))\u{00A0}\(mark)",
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
                    mapIcon: .of(point.kind),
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

/// The plate of a notice (WatchNotice), as wide as its words: a capsule in one line, with its corners in two.
struct StatusPanel: View {
  @Environment(\.palette) private var palette
  @Environment(\.isNoticeOneLine) private var isOneLine
  @Environment(\.layoutDirection) private var layoutDirection
  let text: String
  let systemImage: String?
  /// Of a place of the map, in place of the image.
  var mapIcon: WatchMapIcon?
  let color: Color
  /// The text's without its own.
  var imageColor: Color?
  /// Turns the image, degrees clockwise: an arrow pointing a way.
  var imageRotation: Double = 0
  /// A number after the text, never running with it nor cut (V-45): the distance back to the route.
  var value: String?
  /// The widest that number becomes: its place, or the plate would change with each position.
  var widestValues: [String] = []
  /// A sentence: in two lines instead of the sign, whose meaning it says.
  var isWrapped = false
  /// Where the whole does not fit.
  var shorterText: String?

  private static let font = UIFont.systemFont(ofSize: 13, weight: .semibold)

  /// How the words, the sign and the number are laid out.
  private struct Form: Hashable {
    enum Place {
      /// Beside each other, the sign and the number in the middle of the height.
      case row
      /// The sign and the number over the words: beside the panel there is seldom room for all in a row.
      case over
    }

    let text: String
    var scale: CGFloat = 1
    var lines = 1
    var place = Place.row
    var hasSign = true
    var runs = false

    var isLow: Bool { lines == 1 && place == .row }
  }

  /// A line smaller than this is worse than two.
  private static let oneLineScale = 0.9

  /// In the order they are tried, the largest words first: in a row, in one line, then in two; with a number it and the
  /// sign over the words, without one the words alone; the same smaller; running.
  private var forms: [Form] {
    let texts = [text, shorterText].compactMap { $0 }
    let running = Form(text: texts.last ?? "", place: isOneLine || value == nil ? .row : .over,
                       hasSign: !isWrapped || isOneLine, runs: true)
    guard !isOneLine else {
      return texts.flatMap { text in RowTextFit.scales.map { Form(text: text, scale: $0) } } + [running]
    }
    let large = RowTextFit.scales.filter { $0 >= Self.oneLineScale }
    let small = RowTextFit.scales.filter { $0 < Self.oneLineScale }
    return texts.flatMap { text in sized(text, large) + small.flatMap { sized(text, [$0]) } } + [running]
  }

  private func sized(_ text: String, _ scales: [CGFloat]) -> [Form] {
    func inLines(hasSign: (Int) -> Bool) -> [Form] {
      (wraps(text) ? [1, 2] : [1]).flatMap { lines in
        scales.map { Form(text: text, scale: $0, lines: lines, hasSign: hasSign(lines)) }
      }
    }
    let row = inLines { $0 == 1 || !isWrapped }
    if value != nil {
      return row + scales.map { Form(text: text, scale: $0, place: .over) }
    }
    return isWrapped ? row : row + inLines { _ in false }
  }

  /// Not of one word.
  private func wraps(_ text: String) -> Bool {
    RowTextFit.width(of: text, font: Self.font, maxLines: 2) < RowTextFit.width(of: text, font: Self.font, maxLines: 1)
  }

  var body: some View {
    ViewThatFits(in: .horizontal) {
      ForEach(forms, id: \.self) { form in
        laidOut(form)
          .frame(height: isOneLine ? 24 : form.isLow ? 28 : 40)
          .padding(.horizontal, form.isLow ? 10 : 6)
      }
    }
    .foregroundStyle(palette.noticeText)
    .background(color, in: shape)
    .overlay {
      // The dark one melts into a dark map and into the cards.
      if color == palette.noticeSurface {
        shape.strokeBorder(palette.panelEdge, lineWidth: 1)
      }
    }
    // A tap on it is of the notice, not of the map under it, where it dropped a pin.
    .contentShape(shape)
    .onTapGesture {}
    // One element of the text: hidden, the symbol was still read by its own name ("Location North") before it.
    .told([text, value].compactMap { $0 }.joined(separator: ", ").signsInWords)
  }

  /// Of one line's height: in two lines the corners stay.
  private var shape: RoundedRectangle {
    RoundedRectangle(cornerRadius: isOneLine ? 12 : 14)
  }

  @ViewBuilder private func laidOut(_ form: Form) -> some View {
    switch form.place {
    case .row:
      HStack(spacing: 6) {
        if form.hasSign {
          sign
        }
        words(form)
        // Above the cards the only line has to hold all.
        number(alignment: .trailing, scale: isOneLine ? form.scale : 1)
      }
    case .over:
      VStack(alignment: .leading, spacing: 1) {
        HStack(spacing: 6) {
          sign
          number(alignment: .leading)
        }
        words(form)
      }
    }
  }

  @ViewBuilder private func words(_ form: Form) -> some View {
    let font = Self.font.withSize(Self.font.pointSize * form.scale)
    if form.runs {
      // Under the number a little smaller yet, before it runs: beside the panel of the smallest watch that is enough.
      MarqueeText(text: form.text, fitScale: form.place == .over ? 0.7 : 1)
        .font(Font(font as CTFont))
    } else {
      Text(form.text)
        .font(Font(font as CTFont))
        // As RowText: chosen by the counted lines, one more is better than a cut text.
        .lineLimit(form.lines == 1 ? 1 : nil)
        .typesettingLanguage(.init(languageCode: .english))
        .fixedSize(horizontal: false, vertical: true)
        .frame(width: RowTextFit.width(of: form.text, font: font, maxLines: form.lines), alignment: .leading)
    }
  }

  @ViewBuilder private var sign: some View {
    if let mapIcon {
      // As narrow as the signs: beside the smallest watch's panel a wider one is left out.
      MapGlyphView(icon: mapIcon, size: 15, color: palette.noticeText)
        .padding(.horizontal, -2.5)
    } else if let systemImage {
      Image(systemName: systemImage)
        .font(Font(Self.font as CTFont))
        .rotationEffect(.degrees(imageRotation))
        // A way on the map is not mirrored right to left, a sign of its own is.
        .environment(\.layoutDirection, imageRotation == 0 ? layoutDirection : .leftToRight)
        .foregroundStyle(imageColor ?? palette.noticeText)
    } else {
      ProgressView()
        .frame(width: 16, height: 16)
    }
  }

  @ViewBuilder private func number(alignment: HorizontalAlignment, scale: CGFloat = 1) -> some View {
    if let value {
      ZStack(alignment: Alignment(horizontal: alignment, vertical: .center)) {
        ForEach(widestValues, id: \.self) { Text($0).hidden() }
        Text(value)
      }
      .font(.system(size: 15 * scale, weight: .bold, design: .rounded).monospacedDigit())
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
    return "\(words) • \(L("watch_sunset")) \(sunset.formatted(date: .omitted, time: .shortened))"
  }

  var isDark: Bool {
    light == .afterDark
  }
}
