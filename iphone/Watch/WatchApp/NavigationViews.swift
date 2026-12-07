import Charts
import CoreLocation
import SwiftUI
import WatchKit

/// The next turn, as at the top of the phone's navigation screen: its direction, the distance to it, the
/// street after it and the turn after it when that one follows soon.
struct TurnPanel: View {
  let details: WatchNavigationDetails

  var body: some View {
    HStack(spacing: 8) {
      Image(systemName: details.turn.systemImage)
        .font(.system(size: 28, weight: .semibold))
        .overlay(alignment: .bottomTrailing) {
          if let exit = details.roundaboutExit {
            Text("\(exit)")
              .font(.system(size: 11, weight: .bold))
              .offset(x: 4, y: 4)
          }
        }
        .frame(minWidth: 32)
      VStack(alignment: .leading, spacing: 0) {
        if let distance = details.distanceToTurn {
          Text(distance.formatted)
            .font(.title3.weight(.semibold))
        }
        if let street = details.nextStreet {
          Text(street)
            .font(.footnote)
        }
      }
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      Spacer(minLength: 0)
      if let then = details.thenTurn {
        VStack(spacing: 0) {
          Text(L("then_turn"))
            .font(.system(size: 10))
          Image(systemName: then.systemImage)
            .font(.footnote.weight(.semibold))
        }
        .opacity(0.85)
      }
    }
    .foregroundStyle(.white)
    .padding(.horizontal, 10)
    .padding(.vertical, 6)
    .background(Color.navigationPanel, in: RoundedRectangle(cornerRadius: 14))
  }
}

/// A state of the navigation instead of the next turn: off the route, recalculating.
struct StatusPanel: View {
  let text: String
  let systemImage: String?
  let color: Color

  var body: some View {
    HStack(spacing: 8) {
      if let systemImage {
        Image(systemName: systemImage)
      } else {
        ProgressView()
          .frame(width: 20, height: 20)
      }
      Text(text)
        .font(.headline)
        .lineLimit(2)
        .minimumScaleFactor(0.7)
      Spacer(minLength: 0)
    }
    .foregroundStyle(.white)
    .padding(.horizontal, 10)
    .padding(.vertical, 8)
    .background(color, in: RoundedRectangle(cornerRadius: 14))
  }
}

/// The route being planned, in the middle of the map, so that the wait is visible; cancel stops it.
struct PlanningPanel: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    VStack(spacing: 8) {
      ProgressView()
      Text(L("watch_route_calculating"))
        .font(.headline)
        .multilineTextAlignment(.center)
      if let name = navigator.destination?.name, !name.isEmpty {
        Text(name)
          .font(.footnote)
          .foregroundStyle(.secondary)
          .lineLimit(2)
          .multilineTextAlignment(.center)
      }
      Button(L("cancel"), role: .cancel, action: navigator.cancel)
    }
    .padding(12)
    .background(.black.opacity(0.85), in: RoundedRectangle(cornerRadius: 16))
    .padding(.horizontal, 10)
  }
}

/// A workout without a route at the bottom of the map: its time, distance and heart rate.
struct WorkoutPanel: View {
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession

  var body: some View {
    VStack(spacing: 2) {
      if let start = navigator.startTime {
        Text(timerInterval: start ... .distantFuture, countsDown: false)
          .font(.system(.headline, design: .rounded).monospacedDigit())
          .foregroundStyle(.yellow)
      }
      HStack(spacing: 6) {
        Text(WatchDistance(value: navigator.traveledDistance, unit: .meters).formatted)
        if let heartRate = workout.metrics.heartRate {
          Text("\(Image(systemName: "heart.fill"))\(Int(heartRate.rounded()))")
            .foregroundStyle(.red)
        }
      }
      .font(.caption2)
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .padding(.horizontal, 10)
    .padding(.vertical, 4)
    .background(.black.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
  }
}

/// Starts a workout without a route, as the Workout app: walk, ride or drive; its start is kept to go back.
struct StartWorkoutScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      RouteTypeButtons { type in
        app.path.removeAll()
        navigator.startWorkout(type: type)
        app.map.showMyPosition()
      }
      .listRowBackground(Color.clear)
      Text(L("watch_start_workout_hint"))
        .font(.footnote)
        .foregroundStyle(.secondary)
        .listRowBackground(Color.clear)
    }
    .navigationTitle(L("watch_start_workout"))
  }
}

/// What is left of the route, as at the bottom of the phone's navigation screen.
struct RemainingView: View {
  let details: WatchNavigationDetails
  /// Of the workout of the navigation on the watch.
  var heartRate: Double?

  var body: some View {
    VStack(spacing: 2) {
      HStack(spacing: 4) {
        if let seconds = details.remainingTimeSeconds {
          Text(Duration.seconds(seconds).formattedForRoute)
            .font(.headline)
          Text(Date.now.addingTimeInterval(TimeInterval(seconds)), style: .time)
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      HStack(spacing: 6) {
        if let distance = details.remainingDistance {
          Text(distance.formatted)
        }
        // The climbing left, as outdoor apps show it.
        if let ascent = details.remainingAscent, ascent > 0 {
          Text("↗ \(Measurement.altitude(ascent))")
        }
        if let heartRate {
          HStack(spacing: 1) {
            Image(systemName: "heart.fill")
              .foregroundStyle(.red)
            Text("\(Int(heartRate.rounded()))")
          }
        }
      }
      .font(.caption2)
      if let completion = details.completion {
        // Thinner than the system progress bar.
        Capsule()
          .fill(.white.opacity(0.25))
          .overlay(alignment: .leading) {
            GeometryReader { geometry in
              Capsule()
                .fill(.green)
                .frame(width: geometry.size.width * completion)
            }
          }
          .frame(height: 3)
      }
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .padding(.horizontal, 10)
    .padding(.vertical, 4)
    .background(.black.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
  }
}

/// The built route before the start: its length and time, opening its overview, start and cancel.
struct RoutePreview: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    Button(role: .cancel, action: navigator.cancel) {
      Image(systemName: "xmark")
    }
    Button {
      app.path.append(.routeOverview)
    } label: {
      VStack(spacing: 0) {
        Text(WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted)
          .font(.headline)
        if let elevation = navigator.elevation {
          Text("↗ \(Measurement.altitude(elevation.ascent))")
            .font(.caption2)
            .foregroundStyle(.secondary)
        } else {
          Text(Duration.seconds(navigator.timeSeconds).formattedForRoute)
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .padding(.horizontal, 8)
      .padding(.vertical, 4)
      .background(.black.opacity(0.75), in: Capsule())
    }
    .buttonStyle(.plain)
    Button(action: navigator.start) {
      Text(L("p2p_start"))
        .lineLimit(1)
        .minimumScaleFactor(0.6)
    }
    .fixedSize()
    .tint(.green)
  }
}

/// The route before the start, as the phone's route preview: time, length, arrival and heights.
struct RouteOverviewScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      Section {
        VStack(alignment: .leading, spacing: 2) {
          Text(Duration.seconds(navigator.timeSeconds).formattedForRoute)
            .font(.title3.weight(.semibold))
          HStack(spacing: 4) {
            Text(WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted)
            Text("•")
            Text(Date.now.addingTimeInterval(navigator.timeSeconds), style: .time)
          }
          .font(.footnote)
          .foregroundStyle(.secondary)
        }
      }
      // As the phone's route points: the stops in their order, each removed by a swipe.
      if !navigator.stops.isEmpty {
        Section {
          ForEach(Array(navigator.stops.enumerated()), id: \.element.id) { index, stop in
            Label {
              Text(stop.name)
                .lineLimit(2)
            } icon: {
              Text("\(index + 1)")
                .font(.footnote.weight(.bold))
                .frame(width: 22, height: 22)
                .background(.orange, in: Circle())
            }
            .swipeActions {
              Button(role: .destructive) {
                navigator.removeStop(stop)
              } label: {
                Label(L("placepage_remove_stop"), systemImage: "minus.circle")
              }
            }
          }
          Label(navigator.destination?.name ?? "", systemImage: "flag.checkered")
            .lineLimit(2)
        }
      }
      if let elevation = navigator.elevation {
        Section {
          ElevationView(elevation: elevation)
        }
      }
      Section {
        Button(L("p2p_start")) {
          app.path.removeAll()
          navigator.start()
        }
        .foregroundStyle(.green)
        // As the phone's reverse button for a trail.
        if navigator.canReverse {
          Button {
            navigator.reverse()
          } label: {
            Label(L("reverse_route"), systemImage: "arrow.up.arrow.down")
          }
        }
        Button(L("cancel"), role: .cancel) {
          app.path.removeAll()
          navigator.cancel()
        }
      }
    }
    .navigationTitle(navigator.destination?.name ?? "")
  }
}

/// The elevation chart with the ascent, descent and the lowest and highest points, as on the phone. A mark
/// shows the position on a route or the tapped point of a trail; a tap on the chart shows any point until
/// the next tap, as the finger would hide the chart while held on it.
struct ElevationView: View {
  let elevation: WatchElevation
  /// Meters from the start; the trail's tapped point by default.
  var mark: Double?

  @State private var selection: Double?

  private struct Point: Identifiable {
    var id: Int
    var distance: Double
    var altitude: Double
  }

  var body: some View {
    let points = zip(elevation.distances, elevation.altitudes).enumerated().map { index, pair in
      Point(id: index, distance: pair.0.doubleValue, altitude: pair.1.doubleValue)
    }
    VStack(alignment: .leading, spacing: 6) {
      if let shown = selection ?? markDistance, let altitude = Self.altitude(at: shown, of: points) {
        HStack(spacing: 4) {
          Image(systemName: selection == nil ? "mappin" : "hand.point.up.left.fill")
          Text("\(WatchDistance(value: shown, unit: .meters).formatted) · \(Measurement.altitude(Int(altitude.rounded())))")
        }
        .font(.caption2)
        .foregroundStyle(selection == nil ? .orange : .primary)
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        // From the mark to the chosen point: how far and how high, as to a summit ahead.
        if let selection, let mark = markDistance, let from = Self.altitude(at: mark, of: points),
           let to = Self.altitude(at: selection, of: points) {
          let climb = Int((to - from).rounded())
          Text("↔ \(WatchDistance(value: abs(selection - mark), unit: .meters).formatted) · \(climb >= 0 ? "↗" : "↘") \(Measurement.altitude(abs(climb)))")
            .font(.caption2)
            .foregroundStyle(.orange)
            .lineLimit(1)
            .minimumScaleFactor(0.7)
        }
      }
      chart(points)
      Grid(alignment: .leading, horizontalSpacing: 10, verticalSpacing: 2) {
        GridRow {
          value(L("elevation_profile_ascent"), "arrow.up.right", elevation.ascent)
          value(L("elevation_profile_descent"), "arrow.down.right", elevation.descent)
        }
        GridRow {
          value(L("elevation_profile_min_elevation"), "arrow.down.to.line", elevation.minAltitude)
          value(L("elevation_profile_max_elevation"), "arrow.up.to.line", elevation.maxAltitude)
        }
      }
    }
  }

  private var markDistance: Double? {
    mark ?? elevation.entryDistance?.doubleValue
  }

  private func chart(_ points: [Point]) -> some View {
    // Some room above and below, and a flat track does not look steep.
    let padding = max(Double(elevation.maxAltitude - elevation.minAltitude) * 0.1, 10)
    let low = Double(elevation.minAltitude) - padding
    let high = Double(elevation.maxAltitude) + padding
    let markPoint = markDistance.flatMap { distance in
      Self.altitude(at: distance, of: points).map { Point(id: -1, distance: distance, altitude: $0) }
    }
    let selectedPoint = selection.flatMap { distance in
      Self.altitude(at: distance, of: points).map { Point(id: -2, distance: distance, altitude: $0) }
    }
    return Chart {
      ForEach(points) { point in
        AreaMark(x: .value("distance", point.distance), yStart: .value("low", low),
                 yEnd: .value("altitude", point.altitude))
          .foregroundStyle(.linearGradient(colors: [.green.opacity(0.6), .green.opacity(0.1)], startPoint: .top,
                                           endPoint: .bottom))
        LineMark(x: .value("distance", point.distance), y: .value("altitude", point.altitude))
          .foregroundStyle(.green)
          .lineStyle(StrokeStyle(lineWidth: 2))
      }
      if let markPoint {
        RuleMark(x: .value("distance", markPoint.distance))
          .foregroundStyle(.orange.opacity(0.6))
          .lineStyle(StrokeStyle(lineWidth: 1))
        PointMark(x: .value("distance", markPoint.distance), y: .value("altitude", markPoint.altitude))
          .foregroundStyle(.orange)
          .symbolSize(40)
      }
      if let selectedPoint {
        RuleMark(x: .value("distance", selectedPoint.distance))
          .foregroundStyle(.white.opacity(0.7))
          .lineStyle(StrokeStyle(lineWidth: 1))
        PointMark(x: .value("distance", selectedPoint.distance), y: .value("altitude", selectedPoint.altitude))
          .foregroundStyle(.white)
          .symbolSize(30)
      }
    }
    .chartOverlay { proxy in
      GeometryReader { geometry in
        Rectangle()
          .fill(.clear)
          .contentShape(Rectangle())
          .onTapGesture { location in
            guard let plot = proxy.plotFrame else { return }
            let x = location.x - geometry[plot].origin.x
            // A tap at the shown point hides it.
            if let selection, let shownX = proxy.position(forX: selection), abs(shownX - x) < 12 {
              self.selection = nil
            } else {
              selection = proxy.value(atX: x, as: Double.self).map { max($0, 0) }
            }
          }
      }
    }
    .chartYScale(domain: low ... high)
    .chartXScale(domain: 0 ... max(points.last?.distance ?? 1, 1))
    .chartXAxis {
      AxisMarks(values: .automatic(desiredCount: 3)) { value in
        AxisGridLine()
        AxisValueLabel {
          if let meters = value.as(Double.self) {
            Text(WatchDistance(value: meters, unit: .meters).formatted)
          }
        }
      }
    }
    .chartYAxis {
      AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) { value in
        AxisGridLine()
        AxisValueLabel {
          if let meters = value.as(Double.self) {
            Text("\(Int(meters))")
          }
        }
      }
    }
    .frame(height: 90)
  }

  /// Interpolated between the chart's points.
  private static func altitude(at distance: Double, of points: [Point]) -> Double? {
    guard let first = points.first, let last = points.last else { return nil }
    guard distance > first.distance else { return first.altitude }
    guard distance < last.distance else { return last.altitude }
    guard let next = points.firstIndex(where: { $0.distance >= distance }), next > 0 else { return nil }
    let from = points[next - 1], to = points[next]
    let span = to.distance - from.distance
    return span > 0 ? from.altitude + (to.altitude - from.altitude) * (distance - from.distance) / span : to.altitude
  }

  private func value(_ title: String, _ image: String, _ meters: Int) -> some View {
    VStack(alignment: .leading, spacing: 0) {
      Text(title)
        .font(.system(size: 11))
        .foregroundStyle(.secondary)
      Label(Measurement.altitude(meters), systemImage: image)
        .font(.footnote)
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
  }
}

/// The navigation as a workout, as the watch's workouts show one: time, heart rate, distance, speed, steps
/// and energy, with what is left of the route and the position on its elevation chart.
struct NavigationStatsScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced

  var body: some View {
    List {
      if let start = navigator.startTime {
        Section {
          // Each second while the wrist is up, each minute with it down.
          TimelineView(.periodic(from: start, by: isLuminanceReduced ? 60 : 1)) { context in
            metrics(elapsed: context.date.timeIntervalSince(start))
          }
        }
      }
      if navigator.phase == .navigating, let details = navigator.details {
        Section {
          RemainingView(details: details)
            .listRowBackground(Color.clear)
        }
      }
      if navigator.phase == .navigating, let elevation = navigator.elevation {
        Section {
          ElevationView(elevation: elevation, mark: navigator.passedMeters)
        }
      }
      // At the end of the screen, as the Workout app keeps its controls off the metrics.
      if !isLuminanceReduced {
        Section {
          NavigationControls()
            .listRowBackground(Color.clear)
        }
      }
    }
    .navigationTitle(navigator.destination?.name ?? L("watch_workout"))
    .onChange(of: navigator.activity == nil) { _, ended in
      if ended {
        app.path.removeAll { $0 == .navigationStats }
      }
    }
  }

  private func metrics(elapsed: TimeInterval) -> some View {
    let distance = navigator.traveledDistance
    let metrics = workout.metrics
    return VStack(alignment: .leading, spacing: 6) {
      Text(isLuminanceReduced ? Duration.seconds(elapsed).formattedForRoute
        : Duration.seconds(elapsed).formatted(.time(pattern: elapsed >= 3600 ? .hourMinuteSecond : .minuteSecond)))
        .font(.system(.title2, design: .rounded).monospacedDigit().weight(.semibold))
        .foregroundStyle(.yellow)
        .accessibilityLabel(L("watch_elapsed_time"))
      Grid(alignment: .leading, horizontalSpacing: 10, verticalSpacing: 6) {
        GridRow {
          value(L("watch_heart_rate"), "heart.fill", .red,
                metrics.heartRate.map { "\(Int($0.rounded()))" } ?? "–")
          value(L("placepage_distance"), "point.topleft.down.to.point.bottomright.curvepath", .green,
                WatchDistance(value: distance, unit: .meters).formatted)
        }
        GridRow {
          value(L("watch_average_speed"), "speedometer", .cyan,
                elapsed > 0 ? Measurement.speed(distance / elapsed) : "–")
          value(L("watch_steps"), "shoeprints.fill", .orange, metrics.steps.map { $0.formatted() } ?? "–")
        }
        GridRow {
          value(L("watch_active_energy"), "flame.fill", .pink, metrics.energyKcal.map(Measurement.energy) ?? "–")
          Color.clear.frame(height: 0)
        }
      }
      if !workout.isMeasuring {
        Text(L("watch_health_hint"))
          .font(.system(size: 11))
          .foregroundStyle(.secondary)
      }
    }
  }

  private func value(_ title: String, _ image: String, _ color: Color, _ text: String) -> some View {
    VStack(alignment: .leading, spacing: 0) {
      Label(title, systemImage: image)
        .font(.system(size: 11))
        .foregroundStyle(color)
      Text(text)
        .font(.system(.body, design: .rounded).monospacedDigit())
    }
    .lineLimit(1)
    .minimumScaleFactor(0.6)
  }
}

/// The controls of the navigation, as the Workout app's: lock the screen against touches (water lock, until
/// the Digital Crown turns), stop.
struct NavigationControls: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @State private var isAskingWayBack = false

  var body: some View {
    VStack(spacing: 10) {
      HStack(alignment: .top, spacing: 12) {
        control(L("watch_water_lock"), "drop.fill", .cyan) {
          WKInterfaceDevice.current().enableWaterLock()
        }
        StopNavigationButton { ask in
          control(L("navigation_stop_button"), "xmark", .red, action: ask)
        }
      }
      // As the Compass app's Backtrack.
      if navigator.canGoBackToStart {
        control(L("watch_back_to_start"), "arrow.uturn.backward", .green) {
          isAskingWayBack = true
        }
      }
    }
    .frame(maxWidth: .infinity)
    .confirmationDialog(L("watch_back_to_start"), isPresented: $isAskingWayBack, titleVisibility: .visible) {
      Button(L("watch_back_same_way")) { goBack(sameWay: true) }
      Button(L("watch_back_by_route")) { goBack(sameWay: false) }
      Button(L("cancel"), role: .cancel) {}
    }
  }

  private func goBack(sameWay: Bool) {
    app.path.removeAll()
    navigator.backToStart(sameWay: sameWay)
  }

  private func control(_ title: String, _ image: String, _ color: Color,
                       action: @escaping () -> Void) -> some View {
    VStack(spacing: 4) {
      Button(action: action) {
        Image(systemName: image)
          .font(.title3.weight(.semibold))
          .foregroundStyle(color)
          .frame(width: 64, height: 44)
          .background(color.opacity(0.25), in: Capsule())
      }
      .buttonStyle(.plain)
      Text(title)
        .font(.footnote)
        .lineLimit(1)
        .minimumScaleFactor(0.7)
    }
  }
}

/// Stops the navigation after "Stop navigation?", unless that is turned off in the settings, as the Workout
/// app ends a workout; then its summary is shown on the map.
struct StopNavigationButton<Label: View>: View {
  @ViewBuilder let label: (_ ask: @escaping () -> Void) -> Label
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @AppStorage(Navigator.stopConfirmationKey) private var confirms = true
  @State private var isAsking = false

  var body: some View {
    label {
      if confirms, navigator.activity != nil {
        isAsking = true
      } else {
        stop()
      }
    }
    .confirmationDialog(L("watch_stop_navigation_question"), isPresented: $isAsking, titleVisibility: .visible) {
      Button(L("navigation_stop_button"), role: .destructive, action: stop)
      Button(L("cancel"), role: .cancel) {}
    }
  }

  private func stop() {
    app.path.removeAll()
    navigator.stop()
  }
}

extension Color {
  /// The panel of the next turn, as the phone's navigation.
  static let navigationPanel = Color(red: 0.12, green: 0.45, blue: 0.24)
}

extension Duration {
  /// Like "1 h 5 min" or "16 min".
  var formattedForRoute: String {
    formatted(.units(allowed: [.hours, .minutes], width: .narrow))
  }
}

extension Measurement where UnitType == UnitEnergy {
  static func energy(_ kilocalories: Double) -> String {
    Measurement<UnitEnergy>(value: kilocalories, unit: .kilocalories)
      .formatted(.measurement(width: .abbreviated, usage: .workout, numberFormatStyle: .number.precision(.fractionLength(0))))
  }
}

extension Measurement where UnitType == UnitSpeed {
  /// In km/h or mph, as the user's units.
  static func speed(_ metersPerSecond: Double) -> String {
    Measurement<UnitSpeed>(value: metersPerSecond, unit: .metersPerSecond)
      .converted(to: MapModel.isImperial ? .milesPerHour : .kilometersPerHour)
      .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                              numberFormatStyle: .number.precision(.fractionLength(1))))
  }
}

extension Measurement where UnitType == UnitLength {
  /// A height in meters, in the user's units.
  static func altitude(_ meters: Int) -> String {
    let metric = !MapModel.isImperial
    return Measurement(value: Double(meters), unit: UnitLength.meters)
      .converted(to: metric ? .meters : .feet)
      .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                              numberFormatStyle: .number.precision(.fractionLength(0))))
  }
}

/// A place selected on the map, as the phone's place page: its name or coordinates, the distance to it, a
/// route there and sharing it.
struct PlaceScreen: View {
  let place: SelectedPlace
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    let title = place.name ?? String(format: "%.5f, %.5f", place.coordinate.latitude, place.coordinate.longitude)
    List {
      Section {
        VStack(alignment: .leading, spacing: 2) {
          Text(title)
            .font(.headline)
          if let location = model.myLocation {
            let meters = location.distance(from: CLLocation(latitude: place.coordinate.latitude,
                                                            longitude: place.coordinate.longitude))
            Text(WatchDistance(value: meters, unit: .meters).formatted)
              .font(.footnote)
              .foregroundStyle(.secondary)
          }
        }
      }
      if navigator.canAddStop {
        Button {
          app.selection = nil
          app.addStop(name: title, latitude: place.coordinate.latitude, longitude: place.coordinate.longitude)
        } label: {
          Label(L("placepage_add_stop"), systemImage: "plus.circle")
        }
      }
      Section(L("p2p_to_here")) {
        RouteTypeButtons { type in
          app.selection = nil
          app.route(to: title, latitude: place.coordinate.latitude, longitude: place.coordinate.longitude, type: type)
        }
        .listRowBackground(Color.clear)
      }
      if let url = URL(string: MWMWatchMap.shareURL(at: place.coordinate, zoom: model.zoom, name: place.name ?? "")) {
        let subject = place.name.map { String(format: L("share_place_subject"), $0) } ?? L("share_place_subject_default")
        ShareLink(item: url, subject: Text(subject), message: Text(subject)) {
          Label(L("share"), systemImage: "square.and.arrow.up")
        }
      }
    }
  }
}

/// A trail tapped on the map, shown there as the phone's place page of a route, small to keep the map in
/// sight: its name, length and climbing (a tap opens its details); the other trails under the finger are
/// flipped through.
struct TrailPreviewCard: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    if let preview = app.trailPreview {
      let trail = preview.trail
      HStack(spacing: 2) {
        if preview.trails.count > 1 {
          flipButton("chevron.left", by: -1)
        }
        Button {
          app.path = [.trail(preview.index)]
        } label: {
          HStack(spacing: 6) {
            Image(systemName: trail.kind.systemImage)
              .foregroundStyle(Color(argb: trail.argb))
            VStack(alignment: .leading, spacing: 0) {
              Text(trail.name)
                .font(.footnote.weight(.semibold))
              if let elevation = app.previewElevation, let length = elevation.distances.last?.doubleValue {
                Text("\(WatchDistance(value: length, unit: .meters).formatted) · ↗ \(Measurement.altitude(elevation.ascent))")
                  .font(.caption2)
                  .foregroundStyle(.secondary)
              }
            }
            .lineLimit(1)
            .minimumScaleFactor(0.7)
            Spacer(minLength: 0)
          }
        }
        .buttonStyle(.plain)
        if preview.trails.count > 1 {
          flipButton("chevron.right", by: 1)
        }
      }
      .padding(.horizontal, 8)
      .padding(.vertical, 4)
      .background(.black.opacity(0.8), in: RoundedRectangle(cornerRadius: 12))
    }
  }

  private func flipButton(_ image: String, by step: Int) -> some View {
    Button {
      guard var preview = app.trailPreview else { return }
      preview.index = (preview.index + step + preview.trails.count) % preview.trails.count
      app.trailPreview = preview
    } label: {
      Image(systemName: image)
        .frame(width: 22, height: 30)
    }
    .buttonStyle(.plain)
  }
}

/// The bottom bar under a trail tapped on the map: close it, or navigate along it from the tapped point.
struct TrailPreviewButtons: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    Button(role: .cancel) {
      app.trailPreview = nil
    } label: {
      Image(systemName: "xmark")
    }
    Spacer()
    if let trail = app.trailPreview?.trail {
      Button {
        Task { await app.follow(trail, type: trail.kind.routeType) }
      } label: {
        Image(systemName: trail.kind.routeType == .bicycle ? "bicycle" : "figure.walk")
      }
      .tint(.green)
    }
  }
}
