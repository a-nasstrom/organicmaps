import SwiftUI

/// The workout's metrics in the summary's look, a screen at a time (the crown or a swipe): pages of four tiles
/// (two larger with the large font setting) set by the kind of workout (wearable::workout_metrics), a tile
/// changed by holding it; navigating, a page of what is left of the route; the elevation chart (the route's,
/// colored by its grades, or the heights done) and the heart rate chart in the zones' colors, each a page. The
/// controls' cards are first.
struct NavigationStatsScreen: View {
  @Environment(\.palette) var palette
  @Environment(\.defaultMinListRowHeight) private var rowHeight
  @EnvironmentObject var app: AppModel
  @EnvironmentObject var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession
  @EnvironmentObject private var model: MapModel
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @State private var changing: MetricToChange?
  /// Grows when the user changes a field: the kept pages are read again.
  @State private var changes = 0
  /// The page shown, kept across the screen's updates each second.
  @State private var page = Self.controlsPage

  static let aheadPage = 99
  private static let elevationPage = 100
  private static let heartRatePage = 101
  fileprivate static let controlsPage = 102

  private var kind: WatchWorkoutKind { navigator.workoutKind }
  private var isNavigating: Bool { navigator.phase == .navigating }

  /// The pages kept for the kind and whether navigating, or its defaults.
  private var pages: [[WatchMetric]] {
    _ = changes
    let kept = UserDefaults.standard.string(forKey: MetricPagesKey.key(kind: kind, navigating: isNavigating))
      .flatMap { WatchMetrics.pages(from: $0, kind: kind, navigating: isNavigating) }
    let numbers = kept ?? WatchMetrics.defaultPages(kind: kind, navigating: isNavigating)
    return (model.largeFont ? WatchMetrics.largeType(numbers) : numbers)
      .map { $0.compactMap { WatchMetric(rawValue: $0.intValue) } }
  }

  /// The pages in the core's order, the same as on Wear OS (wearable::screen::GetPages): the controls first, what lies
  /// ahead right after the first fields, as wanted at a stop.
  private var pageOrder: [WatchPage] {
    WatchLists.pages(hasAhead: isNavigating && !navigator.upcomingAhead.isEmpty,
                     hasMoreFields: pages.count > 1,
                     hasRouteHeights: isNavigating && navigator.elevation != nil,
                     heights: UInt(navigator.samples.count { $0.altitude != nil }),
                     heartRates: UInt(navigator.samples.count { $0.heartRate != nil }),
                     hasControls: !isLuminanceReduced)
      .compactMap { WatchPage(rawValue: $0.intValue) }
  }

  var body: some View {
    // Away from the map its notices are told on the controls' page too. No turn is drawn there to give way to.
    let notice = app.notice(beside: app.sidePanel, isTurnShown: false)
    // With the wrist down there are no controls: the first fields stand for them, and they are back with it up.
    TabView(selection: Binding(get: { isLuminanceReduced && page == Self.controlsPage ? 0 : page },
                               set: { shown in
                                 if !isLuminanceReduced {
                                   page = shown
                                 }
                               })) {
      ForEach(pageOrder, id: \.self) { page in
        switch page {
        case .fields: fieldsPage(0)
        case .ahead: aheadPage
        case .controls: controlsPage(telling: notice)
        case .moreFields:
          ForEach(1 ..< pages.count, id: \.self) { fieldsPage($0) }
        case .elevation: elevationPage
        case .heartRate: heartRatePage
        @unknown default: EmptyView()
        }
      }
    }
    .tabViewStyle(.verticalPage)
    // Not on the controls' page, which is gone with the wrist down and could not tell that it is not seen any more.
    .seenNotice(notice, on: .cards, isOnTop: page == Self.controlsPage && app.path.last == .navigationStats)
    .screenTitle(navigator.destination?.name ?? L("watch_workout"))
    .sheet(item: $changing) { change in
      MetricChoices(choices: choices(replacing: change.metric)) { metric in
        replace(change.metric, with: metric)
        changing = nil
      }
    }
    .onChange(of: navigator.activity == nil) { _, ended in
      if ended {
        app.path.removeAll { $0 == .navigationStats }
      }
    }
  }

  /// A page of fields; each second while the wrist is up, each minute with it down. Under the first, once, how to
  /// change them, as on Wear OS.
  private func fieldsPage(_ index: Int) -> some View {
    let page = pages[index]
    return VStack(spacing: 2) {
      TimelineView(.periodic(from: navigator.startTime ?? .now, by: isLuminanceReduced ? 60 : 1)) { context in
        MetricTiles(values: page.map { value(of: $0, now: context.date) }, isLarge: model.largeFont) { field in
          changing = MetricToChange(metric: page[field])
        }
      }
      if index == 0, !isLuminanceReduced {
        RowText([L("watch_metrics_hint")], font: .systemFont(ofSize: 11), alignment: .center)
          .foregroundStyle(.secondary)
      }
    }
    .tag(index)
  }

  @ViewBuilder private var elevationPage: some View {
    if isNavigating, let elevation = navigator.elevation {
      ChartCard(title: L("watch_elevation"), image: "mountain.2.fill", color: palette.accent) {
        ElevationView(elevation: elevation, mark: navigator.passedMeters,
                      type: navigator.destination?.type ?? .pedestrian, showsTotals: false)
      }
      .tag(Self.elevationPage)
    } else {
      ChartCard(title: L("watch_elevation"), image: "mountain.2.fill", color: palette.good) {
        WorkoutAltitudeChart(samples: navigator.samples)
          .equatable()
      }
      .tag(Self.elevationPage)
    }
  }

  private var heartRatePage: some View {
    ChartCard(title: L("watch_heart_rate"), image: "heart.fill", color: palette.heart) {
      WorkoutHeartRateChart(samples: navigator.samples, average: workout.metrics.averageHeartRate,
                            maximum: workout.metrics.maxHeartRate, maxHeartRate: workout.maxHeartRate ?? 0)
        .equatable()
    }
    .tag(Self.heartRatePage)
  }

  /// The notice in a line of its own: the cards stay seen and in reach.
  private func controlsPage(telling notice: WatchNotice) -> some View {
    VStack(spacing: 4) {
      if notice != .none {
        NoticePanel(notice: notice)
          .environment(\.isNoticeOneLine, true)
          .padding(.horizontal, 2)
      }
      GeometryReader { geometry in
        ScrollView {
          VStack(spacing: 6) {
            OutingCards(height: geometry.size.height)
            // The pages of the metrics go on under the crown too; last what of the menu is wanted in an outing.
            Group {
              healthAccess
              Button {
                withMotion { page = 0 }
              } label: {
                row("details", "chart.bar.xaxis")
              }
              ForEach(menuEntries, id: \.self) { menuRow($0) }
            }
            .buttonStyle(.plain)
          }
        }
      }
    }
    .tag(Self.controlsPage)
  }

  /// The core's choice and order, the same as on Wear OS (wearable::screen::GetOutingMenu).
  private var menuEntries: [WatchMenuEntry] {
    WatchLists.outingMenu(isPhoneGuiding: app.isPhoneGuiding, hasPosition: app.myLocationShareURL != nil,
                          hasDirection: app.hasDirection, canSkipStop: navigator.stopToSkip != nil)
      .compactMap { WatchMenuEntry(rawValue: $0.intValue) }
  }

  @ViewBuilder private func menuRow(_ entry: WatchMenuEntry) -> some View {
    switch entry {
    case .goOnWithWatch:
      Button(action: app.goOnWithWatch) {
        row("watch_go_on_with_watch", app.phone.routeState.watchType.systemImage)
      }
    case .stopPhone:
      StopPhoneButton { ask in
        Button(role: .destructive, action: ask) {
          row("navigation_stop_button", "xmark.circle", below: "watch_route_from_iphone", color: palette.danger)
        }
      }
    case .clearDirection:
      Button(action: app.clearDirection) {
        row("watch_clear_direction", "line.diagonal.arrow")
      }
    case .skipStop:
      Button(action: app.skipStop) {
        row(text: navigator.skipLabel ?? "", "forward.end")
      }
    case .pickPoint:
      Button(action: app.startPicking) {
        row("core_placepage_unknown_place", "mappin.and.ellipse")
      }
    case .layers:
      NavigationLink(value: Screen.layers) {
        row("layers_title", "square.3.layers.3d")
      }
    case .shareLocation:
      if let url = app.myLocationShareURL {
        ShareLink(item: url, subject: Text(L("share_my_position")), message: Text(L("share_my_position"))) {
          row("share_my_location", "location")
        }
      }
    case .settings:
      NavigationLink(value: Screen.settings) {
        row("settings", "gearshape")
      }
    default:
      EmptyView()
    }
  }

  /// A row under the cards, of their surface; as high and with the margins of a list's, which are larger on the larger
  /// watches. No color of its own: red is Stop's here.
  private func row(_ title: String, _ image: String, below: String? = nil, color: Color? = nil) -> some View {
    row(text: L(title), image, below: below, color: color)
  }

  private func row(text: String, _ image: String, below: String? = nil, color: Color? = nil) -> some View {
    MarqueeLabel(text, systemImage: image, below: below.map { L($0) })
      .foregroundStyle(color ?? palette.primaryText)
      .scenePadding(.horizontal)
      .frame(maxWidth: .infinity, minHeight: rowHeight, alignment: .leading)
      .background(palette.cardSurface, in: RoundedRectangle(cornerRadius: 14))
      .contentShape(RoundedRectangle(cornerRadius: 14))
  }

  /// Not measured: asked again while the system can ask.
  @ViewBuilder private var healthAccess: some View {
    if !workout.isMeasuring, !workout.isEndedBySystem, workout.canAskHealth {
      Button(action: workout.askHealth) {
        row("watch_health_allow", "heart.fill")
      }
    }
  }

  /// What a field may become: the catalog's for the kind, without what the pages already show.
  private func choices(replacing metric: WatchMetric) -> [WatchMetric] {
    let shown = Set(pages.joined())
    return WatchMetrics.choices(kind: kind, navigating: isNavigating)
      .compactMap { WatchMetric(rawValue: $0.intValue) }
      .filter { $0 == metric || !shown.contains($0) }
  }

  /// The field changed in the kept pages, whichever type size shows them.
  private func replace(_ old: WatchMetric, with new: WatchMetric) {
    let key = MetricPagesKey.key(kind: kind, navigating: isNavigating)
    var numbers = UserDefaults.standard.string(forKey: key)
      .flatMap { WatchMetrics.pages(from: $0, kind: kind, navigating: isNavigating) }
      ?? WatchMetrics.defaultPages(kind: kind, navigating: isNavigating)
    numbers = numbers.map { $0.map { $0.intValue == old.rawValue ? NSNumber(value: new.rawValue) : $0 } }
    UserDefaults.standard.set(WatchMetrics.string(from: numbers), forKey: key)
    changes += 1
  }

  private func value(of metric: WatchMetric, now: Date) -> MetricValue {
    let elapsed = navigator.elapsedSeconds(at: now)
    let distance = navigator.traveledDistance
    let details = navigator.details
    let metrics = workout.metrics
    switch metric {
    case .elapsedTime:
      return MetricValue(metric.title, "stopwatch", palette.pause, isLuminanceReduced
        ? Duration.seconds(elapsed).formattedForRoute
        : Duration.seconds(elapsed).formatted(.time(pattern: elapsed >= 3600 ? .hourMinuteSecond : .minuteSecond)))
    case .distance:
      return MetricValue(metric.title, "point.topleft.down.to.point.bottomright.curvepath", palette.good,
                         WatchDistance(value: distance, unit: .meters).formatted)
    case .currentPace:
      return MetricValue(metric.title, "timer", .cyan, navigator.currentSpeed.flatMap {
        WorkoutSummaryScreen.pace(distance: $0 * 60, duration: 60)
      } ?? "–")
    case .averagePace:
      return MetricValue(metric.title, "timer", .cyan, navigator.averageSpeed(at: now).flatMap {
        WorkoutSummaryScreen.pace(distance: $0 * 60, duration: 60)
      } ?? "–")
    case .currentSpeed:
      return MetricValue(metric.title, "speedometer", .cyan, navigator.currentSpeed.map(Measurement.speed) ?? "–")
    case .averageSpeed:
      return MetricValue(metric.title, "speedometer", .cyan,
                         navigator.averageSpeed(at: now).map(Measurement.speed) ?? "–")
    case .heartRate:
      let rate = metrics.heartRate.map { "\(Int($0.rounded()))" }
      return MetricValue(metric.title, "heart.fill", metrics.heartRate.flatMap(workout.color(ofHeartRate:)) ?? palette.heart,
                         rate ?? "–", spoken: rate.map(Spoken.beats))
    case .heartRateZone:
      let zone = metrics.heartRate.flatMap { rate in
        workout.maxHeartRate.map { WatchMetrics.zone(heartRate: rate, maxHeartRate: $0) }
      } ?? 0
      return MetricValue(metric.title, "heart.circle", metrics.heartRate.flatMap(workout.color(ofHeartRate:)) ?? palette.heart,
                         zone > 0 ? "Z\(zone)" : "–")
    case .ascent:
      return MetricValue(metric.title, "arrow.up.right", palette.accent,
                         navigator.climbs.map { Measurement.altitude($0.ascent) } ?? "–")
    case .altitude:
      return MetricValue(metric.title, "mountain.2.fill", palette.accent,
                         navigator.currentAltitude.map { Measurement.altitude(Int($0.rounded())) } ?? "–")
    case .energy:
      return MetricValue(metric.title, "flame.fill", .pink, navigator.energyKcal.map(Measurement.energy) ?? "–")
    case .steps:
      return MetricValue(metric.title, "shoeprints.fill", palette.accent, metrics.steps.map { $0.formatted() } ?? "–")
    // On the approach both count the way to the route's start, and say so (G7); the arrival is the whole way's.
    case .remainingDistance:
      return MetricValue(details?.toStart == true ? navigator.toStartTitle : metric.title, "flag.checkered", palette.primaryText,
                         details?.remainingDistance?.formatted ?? "–")
    case .remainingTime:
      return MetricValue(details?.toStart == true ? navigator.toStartTitle : metric.title, "hourglass", palette.primaryText,
                         details?.remainingTimeSeconds.map { Duration.seconds($0).formattedForRoute } ?? "–")
    case .arrival:
      // The watch's own arrival with the rests, else the phone's while its route is shown; "+1" on the next day.
      let phone = navigator.phase == .idle && app.isShowingPhoneRoute ? app.phone.details : nil
      return MetricValue(metric.title, "clock", palette.primaryText, navigator.shownArrivalSeconds(phone: phone).map {
        let arrival = now.addingTimeInterval($0)
        return arrival.formatted(date: .omitted, time: .shortened) + Navigator.arrivalDayMark(arrival: arrival, now: now)
      } ?? "–")
    case .clockTime:
      return MetricValue(metric.title, "clock", palette.primaryText, now.formatted(date: .omitted, time: .shortened))
    case .timeToSunset:
      let seconds = navigator.position.flatMap { WatchDaylight.secondsToSunset(at: $0, now: Navigator.now)?.doubleValue }
      return MetricValue(metric.title, "sun.horizon.fill", palette.accent,
                         seconds.map { Duration.seconds($0).formattedForRoute } ?? "–")
    // Of the side panel, not offered here.
    case .remainingAscent:
      return MetricValue(metric.title, "arrow.up.right", palette.accent,
                         details?.remainingAscent.map(Measurement.altitude) ?? "–")
    @unknown default:
      return MetricValue("", "questionmark", palette.primaryText, "–")
    }
  }
}

/// Where the kept pages of each kind of workout are.
private enum MetricPagesKey {
  static func key(kind: WatchWorkoutKind, navigating: Bool) -> String {
    "WatchMetricPages.\(kind.rawValue).\(navigating ? 1 : 0)"
  }
}

/// A field to change, held by the user.
private struct MetricToChange: Identifiable {
  let metric: WatchMetric
  var id: Int { metric.rawValue }
}

/// A chart on a screen of its own, in a card titled as the summary's.
private struct ChartCard<Content: View>: View {
  @Environment(\.palette) private var palette
  let title: String
  let image: String
  let color: Color
  @ViewBuilder let content: Content

  var body: some View {
    // A chart with its figures may be taller than the screen: it scrolls within its page.
    ScrollView {
      VStack(alignment: .leading, spacing: 4) {
        Label(title, systemImage: image)
          .font(.system(size: 13, weight: .medium))
          .foregroundStyle(color)
        content
      }
      .padding(8)
      .frame(maxWidth: .infinity, alignment: .topLeading)
      .background(palette.cardSurface, in: RoundedRectangle(cornerRadius: 14))
    }
  }
}

/// The metrics a field may show, as a list to pick from.
private struct MetricChoices: View {
  let choices: [WatchMetric]
  let onPick: (WatchMetric) -> Void

  var body: some View {
    List(choices, id: \.rawValue) { metric in
      Button {
        onPick(metric)
      } label: {
        MarqueeText(text: metric.title)
      }
    }
    .screenTitle(L("watch_show_here"))
  }
}
