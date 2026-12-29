import Charts
import CoreLocation
import os
import SwiftUI
import WatchKit

/// A point of a navigation's workout, recorded every few seconds for its charts.
struct WorkoutSample: Codable {
  /// Moving seconds since the start: the stops auto-paused left out.
  var time: TimeInterval
  /// Meters done since the start.
  var distance: Double
  var altitude: Double?
  var heartRate: Double?
}

extension [WorkoutSample] {
  /// The active energy from published equations by the body and the way done, when the watch does not
  /// measure it; nil without the user's weight.
  func estimatedEnergyKcal(type: WatchRouteType, profile: BodyProfile) -> Double? {
    guard let weight = profile.weightKg, count > 1 else { return nil }
    return WatchEnergy.activeKcal(type: type, weightKg: weight, ageYears: profile.ageYears ?? 0, sex: profile.sex,
                                  times: map { NSNumber(value: $0.time) },
                                  distances: map { NSNumber(value: $0.distance) },
                                  altitudes: map { NSNumber(value: $0.altitude ?? .nan) },
                                  heartRates: map { NSNumber(value: $0.heartRate ?? 0) })?.doubleValue
  }
}

/// What a navigation did, as the watch's Fitness app sums a workout up: its totals, charts and splits. The
/// last one is kept to look at later.
/// A lap of a workout: its length and moving time.
struct WorkoutLap: Codable {
  var meters: Double
  var seconds: Double
}

struct WorkoutSummary: Codable, Identifiable {
  var id = UUID()
  /// The destination was reached, not the navigation stopped on the way.
  var reached: Bool
  var name: String
  var routeType: Int
  var start: Date
  var end: Date
  var distanceMeters: Double
  var ascentMeters: Int?
  var descentMeters: Int?
  var steps: Int?
  var energyKcal: Double?
  var averageHeartRate: Double?
  var maxHeartRate: Double?
  var samples: [WorkoutSample]
  /// The way done, to show on the map.
  var track: WatchPolyline
  /// The indices of the track's points the way to is not counted (a jump, a vehicle, a pause by hand): the track breaks
  /// there, and its length within the stretches is the distance (run report W3). Nil in older summaries: one stretch.
  var stretchStarts: [Int]? = nil
  /// The time stood still, paused (auto-pause); none in older summaries.
  var pausedSeconds: Double?
  /// The laps marked by hand.
  var laps: [WorkoutLap]?
  /// Recorded without a route; nil in older summaries, where it was not kept.
  var isRecording: Bool?

  /// The track's stretches, the way not counted between them left out.
  var parts: [WatchPolyline] {
    let latLons = track.latLons
    let breaks = Set((stretchStarts ?? []).filter { $0 > 0 && $0 < latLons.count }).sorted() + [latLons.count]
    var from = 0
    return breaks.map { to in
      defer { from = to }
      return WatchPolyline(latLons: Array(latLons[from ..< to]))
    }
  }

  /// Shorter than the core's bound (wearable::workout_events::kShortWorkoutMeters): offered Keep or Delete at once, as
  /// Wear OS's WorkoutSummary.isShort (run report W6).
  var isShort: Bool { distanceMeters < WatchMetrics.shortWorkoutMeters }

  /// The moving time.
  var duration: TimeInterval { max(end.timeIntervalSince(start) - (pausedSeconds ?? 0), 0) }
  /// Nil for a drive or a ride on public transport of an older version: a kind gone from the watches, shown neutral, as
  /// on Wear OS.
  var type: WatchRouteType? { WatchRouteType(kept: routeType) }

  /// The zones, the way up and down, the lowest and highest points, the splits of the unit and the fastest
  /// speed (WatchWorkoutAnalysis).
  func analysis(unitMeters: Double, maxHeartRate: Double) -> WatchWorkoutAnalysis {
    WatchWorkoutAnalysis(times: samples.map { NSNumber(value: $0.time) },
                         distances: samples.map { NSNumber(value: $0.distance) },
                         altitudes: samples.map { NSNumber(value: $0.altitude ?? .nan) },
                         heartRates: samples.map { NSNumber(value: $0.heartRate ?? 0) },
                         unitMeters: unitMeters, maxHeartRate: maxHeartRate)
  }

  /// Meters per second over the last half minute at each sample: GPS speeds are noisy.
  var speeds: [(time: TimeInterval, speed: Double)] {
    let window = 30.0
    var result: [(TimeInterval, Double)] = []
    var from = 0
    for (index, sample) in samples.enumerated() {
      while from < index, sample.time - samples[from].time > window {
        from += 1
      }
      let earlier = samples[from == index ? max(index - 1, 0) : from]
      let time = sample.time - earlier.time
      if time > 0 {
        result.append((sample.time, max(sample.distance - earlier.distance, 0) / time))
      }
    }
    return result
  }

  // MARK: The history

  /// Kept on the watch, the oldest dropped.
  private static let maxKept = 30
  /// Points of the charts and the way kept: enough for the watch's screen.
  private static let maxKeptPoints = 600

  private static var directory: URL? {
    FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first?
      .appendingPathComponent("navigations", isDirectory: true)
  }

  private var fileName: String { "\(Int(start.timeIntervalSince1970)).json" }

  /// Newest first.
  static func loadAll() -> [WorkoutSummary] {
    guard let directory,
          let files = try? FileManager.default.contentsOfDirectory(at: directory, includingPropertiesForKeys: nil)
    else { return [] }
    return files.filter { $0.pathExtension == "json" }
      .compactMap { try? JSONDecoder().decode(WorkoutSummary.self, from: Data(contentsOf: $0)) }
      .sorted { $0.start > $1.start }
  }

  func save() {
    guard let directory = Self.directory else { return }
    var kept = self
    kept.samples = Self.thinned(samples, to: Self.maxKeptPoints)
    // The ends of every stretch stay: the track breaks at the same places.
    let starts = Set(stretchStarts ?? [])
    let points = Set(Self.thinned(Array(track.latLons.indices), to: Self.maxKeptPoints))
      .union(starts).union(starts.map { $0 - 1 })
      .filter { track.latLons.indices.contains($0) }
      .sorted()
    let latLons = track.latLons
    kept.track = WatchPolyline(latLons: points.map { latLons[$0] })
    kept.stretchStarts = points.indices.filter { starts.contains(points[$0]) }
    do {
      try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
      try JSONEncoder().encode(kept).write(to: directory.appendingPathComponent(fileName), options: .atomic)
      // The names are the start times: the first ones are the oldest.
      let files = try FileManager.default.contentsOfDirectory(at: directory, includingPropertiesForKeys: nil)
        .filter { $0.pathExtension == "json" }
        .sorted { (Int($0.deletingPathExtension().lastPathComponent) ?? 0) < (Int($1.deletingPathExtension().lastPathComponent) ?? 0) }
      for file in files.dropLast(Self.maxKept) {
        try? FileManager.default.removeItem(at: file)
      }
    } catch {
      Logger(subsystem: "app.organicmaps.watch", category: "route")
        .error("Cannot keep the navigation summary: \(error.localizedDescription)")
    }
  }

  func delete() {
    guard let directory = Self.directory else { return }
    try? FileManager.default.removeItem(at: directory.appendingPathComponent(fileName))
  }

  /// Evenly spread, with the last one.
  private static func thinned<T>(_ items: [T], to count: Int) -> [T] {
    guard items.count > count, count > 1 else { return items }
    let step = Double(items.count - 1) / Double(count - 1)
    return (0 ..< count).map { items[Int((Double($0) * step).rounded())] }
  }
}

extension WatchRouteType {
  /// A kept value; nil for the car's (2) or public transport's (3), gone from the watches, or an unknown one.
  init?(kept value: Int) {
    guard let type = [WatchRouteType.pedestrian, .bicycle, .ruler].first(where: { $0.rawValue == value }) else {
      return nil
    }
    self = type
  }

  var systemImage: String {
    switch self {
    case .bicycle: "bicycle"
    case .ruler: "ruler"
    default: "figure.walk"
    }
  }

  /// Its name for VoiceOver, not the symbol's.
  var title: String {
    switch self {
    case .bicycle: L("routing_options_cycling")
    case .ruler: L("ruler")
    default: L("routing_options_walking")
    }
  }

  /// Followed with guidance; the ruler only measures, as on the phone.
  var isNavigable: Bool {
    self != .ruler
  }
}

extension WatchRouteType? {
  /// A workout's in the lists; an old one of a kind gone from the watches (nil) has the history's, as on Wear OS.
  var workoutImage: String {
    self?.systemImage ?? "clock.arrow.circlepath"
  }

  /// Of its workouts in the lists, as the Fitness app colors them by activity; an old one of a kind gone from the
  /// watches gray.
  var color: Color {
    switch self {
    case .bicycle: .purple
    case nil: .gray
    default: .green
    }
  }
}

/// The shape of a way, small, as the workout apps show it in their lists.
struct RouteThumbnail: View {
  let lines: [[(Double, Double)]]
  let color: Color
  var size: CGFloat = 36

  var body: some View {
    Canvas { context, canvasSize in
      let points = lines.flatMap { $0 }
      guard let first = points.first else { return }
      // Near enough to the map's projection for a few kilometers: the east scaled by the latitude.
      let scaleX = cos(first.0 * .pi / 180)
      var minX = Double.infinity, maxX = -Double.infinity, minY = Double.infinity, maxY = -Double.infinity
      for (lat, lon) in points {
        minX = min(minX, lon * scaleX)
        maxX = max(maxX, lon * scaleX)
        minY = min(minY, lat)
        maxY = max(maxY, lat)
      }
      let inset = 2.0
      let span = max(maxX - minX, maxY - minY, 1e-9)
      let scale = (min(canvasSize.width, canvasSize.height) - inset * 2) / span
      let offsetX = (canvasSize.width - (maxX - minX) * scale) / 2
      let offsetY = (canvasSize.height - (maxY - minY) * scale) / 2
      var path = Path()
      for line in lines where line.count > 1 {
        for (index, (lat, lon)) in line.enumerated() {
          let point = CGPoint(x: offsetX + (lon * scaleX - minX) * scale, y: offsetY + (maxY - lat) * scale)
          if index == 0 {
            path.move(to: point)
          } else {
            path.addLine(to: point)
          }
        }
      }
      context.stroke(path, with: .color(color), style: StrokeStyle(lineWidth: 1.5, lineCap: .round, lineJoin: .round))
    }
    .frame(width: size, height: size)
  }
}

/// The navigations done on the watch, as the workout apps list them: the shape of the way, the name, when,
/// the distance, time and heart rate.
struct NavigationsScreen: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      if let history = navigator.history {
        if history.isEmpty {
          Text(L("watch_no_workouts"))
            .foregroundStyle(.secondary)
        }
        ForEach(history) { summary in
          NavigationLink(value: Screen.navigation(summary.id)) {
            NavigationRow(summary: summary)
          }
          .deletedBySwipe(asking: L("watch_delete_workout_question")) { navigator.delete(summary) }
        }
      } else {
        ProgressView()
          .frame(maxWidth: .infinity)
      }
    }
    .screenTitle(L("history"))
  }
}

private struct NavigationRow: View {
  @Environment(\.palette) private var palette
  let summary: WorkoutSummary
  @EnvironmentObject private var workout: WorkoutSession
  @EnvironmentObject private var model: MapModel
  /// Its name, else the place nearest its start (S12).
  @State private var name: String?

  var body: some View {
    HStack(spacing: 8) {
      RouteThumbnail(lines: summary.parts.map(\.latLons), color: summary.type.color)
      VStack(alignment: .leading, spacing: 1) {
        HStack(spacing: 3) {
          Image(systemName: summary.type.workoutImage)
            .foregroundStyle(summary.type.color)
          let name = name ?? summary.name
          Text(name.isEmpty ? L("watch_workout") : name)
        }
        .font(.footnote.weight(.semibold))
        // Whole on 40 mm (U7): the year only of a past one, as on Wear OS.
        Text(summary.start.formatted(Calendar.current.isDate(summary.start, equalTo: .now, toGranularity: .year)
            ? .dateTime.day().month(.abbreviated).hour().minute()
            : .dateTime.day().month(.abbreviated).year().hour().minute()))
          .font(.caption2)
          .foregroundStyle(.secondary)
        HStack(spacing: 4) {
          Text(details)
          if let heartRate = summary.averageHeartRate {
            Text("\(Image(systemName: "heart.fill"))\(Int(heartRate.rounded()))")
              .foregroundStyle(workout.color(ofHeartRate: heartRate) ?? palette.heart)
              .accessibilityLabel(Spoken.heartRate(heartRate))
          }
        }
        .font(.caption2)
        .foregroundStyle(.secondary)
      }
      .lineLimit(1)
      .minimumScaleFactor(0.7)
    }
    .task(id: summary.id) {
      name = await model.outingName(summary.name, start: summary.track.latLons.first)
    }
  }

  private var details: String {
    var parts = [WatchDistance(value: summary.distanceMeters, unit: .meters).formatted,
                 Duration.seconds(summary.duration).formattedForRoute]
    return parts.joined(separator: ", ")
  }
}

/// One navigation of the history.
struct NavigationSummaryScreen: View {
  let id: UUID
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    if let summary = navigator.history?.first(where: { $0.id == id }) {
      WorkoutSummaryScreen(summary: summary)
    }
  }
}

/// The summary of a navigation, as the Fitness app shows a workout: the totals, the heart rate, speed and
/// elevation charts, the splits and the way on the map.
struct WorkoutSummaryScreen: View {
  @Environment(\.palette) private var palette
  let summary: WorkoutSummary
  /// Closes the screen before the map shows the way.
  var onShowMap: (() -> Void)?
  /// A track recording just ended: its way is saved as a track, or deleted, as the phone asks.
  var offersSaving = false
  /// A short one just ended is offered to be deleted; not when the user has just chosen to save it.
  var asksAboutShort = true
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var workout: WorkoutSession
  /// What the way went along, matched to the roads once the screen opens.
  @State private var composition: WatchRouteComposition?
  @State private var isDeleting = false
  /// Its name, else the place nearest its start (S12).
  @State private var name: String?
  /// The short workout's question answered with Keep.
  @State private var isShortKept = false

  /// Just ended, over the map: not a summary opened from the history.
  private var isJustEnded: Bool { onShowMap != nil }

  /// A recording is one in the history too, as on Wear OS. A workout where nothing tells what it was: an older summary,
  /// a kind gone from the watches.
  private var title: (key: String, image: String) {
    if summary.reached {
      ("trip_finished", "flag.checkered")
    } else if summary.isRecording == true {
      ("track_recording_title", "record.circle")
    } else if summary.isRecording == nil || summary.type == nil {
      ("watch_workout", "clock.arrow.circlepath")
    } else {
      ("watch_navigation_stopped", "stop.circle")
    }
  }

  var body: some View {
    Group {
      if isJustEnded, asksAboutShort, !isShortKept, summary.isShort {
        // Too short to keep: asked before its summary; Delete asks once more, as on Wear OS.
        QuestionScreen(text: L("watch_short_workout")) {
          AnswerButton(title: L("watch_keep")) { isShortKept = true }
          AnswerButton(title: L("delete"), kind: .destructive) { isDeleting = true }
        }
      } else {
        details
      }
    }
    .confirmationDialog(L("watch_delete_workout_question"), isPresented: $isDeleting,
                        titleVisibility: .visible) {
      Button(L("delete"), role: .destructive, action: delete)
      Button(L("cancel"), role: .cancel) {}
    }
  }

  private var details: some View {
    // The pace on foot only: an old drive is told by its speed too.
    let isPedestrian = summary.type == .pedestrian
    let unitMeters = MapModel.isImperial ? 1609.344 : 1000
    // The zones need the age, as the watch's own workouts do.
    let maxHeartRate = workout.maxHeartRate ?? 0
    let analysis = summary.analysis(unitMeters: unitMeters, maxHeartRate: maxHeartRate)
    return List {
      Section {
        VStack(alignment: .leading, spacing: 4) {
          // The words before their symbol: it goes where both have no room.
          ViewThatFits(in: .horizontal) {
            Label(L(title.key), systemImage: title.image)
              .lineLimit(1)
              .fixedSize()
            MarqueeText(text: L(title.key))
          }
          .font(.headline)
          .foregroundStyle(summary.reached ? palette.good : palette.accent)
          if let name = name ?? (summary.name.isEmpty ? nil : summary.name), !name.isEmpty {
            MarqueeText(text: name)
              .font(.footnote)
          }
          Text("\(summary.start.formatted(date: .abbreviated, time: .shortened))–\(summary.end.formatted(date: .omitted, time: .shortened))")
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      Section {
        // By the values, where a title beside takes two lines.
        Grid(alignment: .bottomLeading, horizontalSpacing: 10, verticalSpacing: 6) {
          GridRow {
            value(L("watch_elapsed_time"), palette.pause, Duration.seconds(summary.duration).formattedForRoute)
            value(L("placepage_distance"), palette.good, WatchDistance(value: summary.distanceMeters, unit: .meters).formatted)
          }
          GridRow {
            if isPedestrian {
              value(L("watch_average_pace"), .cyan, Self.pace(distance: summary.distanceMeters,
                                                              duration: summary.duration) ?? "–")
            } else {
              value(L("watch_average_speed"), .cyan, summary.duration > 0
                ? Measurement.speed(summary.distanceMeters / summary.duration) : "–")
            }
            value(L("watch_heart_rate"), summary.averageHeartRate.flatMap(workout.color(ofHeartRate:)) ?? palette.heart,
                  summary.averageHeartRate.map { "\(Int($0.rounded()))" } ?? "–",
                  spoken: summary.averageHeartRate.map { Spoken.beats("\(Int($0.rounded()))") })
          }
          GridRow {
            value(L("elevation_profile_ascent"), palette.good, summary.ascentMeters.map(Measurement.altitude) ?? "–")
            value(L("elevation_profile_descent"), palette.good, summary.descentMeters.map(Measurement.altitude) ?? "–")
          }
          if let low = analysis.minAltitude, let high = analysis.maxAltitude {
            GridRow {
              value(L("elevation_profile_min_elevation"), palette.good, Measurement.altitude(low.intValue))
              value(L("elevation_profile_max_elevation"), palette.good, Measurement.altitude(high.intValue))
            }
          }
          // How much of the way went up and down, the rest flat, as Samsung Health's slopes.
          if analysis.uphillMeters + analysis.downhillMeters > 0 {
            GridRow {
              value(L("watch_uphill"), .mint, WatchDistance(value: analysis.uphillMeters, unit: .meters).formatted)
              value(L("watch_downhill"), .mint, WatchDistance(value: analysis.downhillMeters, unit: .meters).formatted)
            }
          }
          GridRow {
            value(L("watch_steps"), palette.accent, summary.steps.map { $0.formatted() } ?? "–")
            value(L("watch_active_energy"), .pink, summary.energyKcal.map(Measurement.energy) ?? "–")
          }
          GridRow {
            if isPedestrian {
              value(L("watch_cadence"), palette.accent, cadence.map { "\($0)" } ?? "–")
              value(L("watch_best_pace"), .cyan, analysis.maxSpeed > 0
                ? Self.pace(distance: analysis.maxSpeed * 60, duration: 60) ?? "–" : "–")
            } else {
              value(L("watch_max_speed"), .cyan, analysis.maxSpeed > 0 ? Measurement.speed(analysis.maxSpeed) : "–")
            }
          }
          if let vo2Max = workout.profile.vo2Max {
            GridRow {
              value(L("watch_vo2max"), .mint, vo2Max.formatted(.number.precision(.fractionLength(1))))
            }
          }
        }
      }
      if summary.samples.contains(where: { $0.heartRate != nil }) {
        Section {
          WorkoutHeartRateChart(samples: summary.samples, average: summary.averageHeartRate,
                                maximum: summary.maxHeartRate, maxHeartRate: maxHeartRate)
        } header: {
          Text(L("watch_heart_rate"))
        } footer: {
          // Why the zones are missing, and where to set them.
          if maxHeartRate <= 0 {
            Text(L("watch_heart_zones_hint"))
          }
        }
      }
      let zones = analysis.zoneSeconds.map(\.doubleValue)
      if zones.contains(where: { $0 > 0 }) {
        Section(L("watch_heart_rate_zones")) {
          HeartRateZones(seconds: zones, maxHeartRate: maxHeartRate)
        }
      }
      if summary.speeds.count > 1 {
        Section("\(L("watch_speed")), \(Measurement<UnitSpeed>.speedUnit)") {
          speedChart(most: analysis.maxSpeed)
        }
      }
      if summary.samples.filter({ $0.altitude != nil }).count > 1 {
        Section(L("watch_elevation")) {
          WorkoutAltitudeChart(samples: summary.samples)
        }
      }
      // As the route overview tells it before the start, for the way done.
      if let composition {
        Section(NSLocalizedString("type.psurface", tableName: "LocalizableTypes", comment: "")) {
          CompositionView(parts: RouteParts.surfaces(composition))
        }
        Section(L("watch_road_types")) {
          CompositionView(parts: RouteParts.ways(composition))
        }
      }
      // The laps marked by hand, with their length and moving time.
      if let laps = summary.laps, !laps.isEmpty {
        Section(L("watch_laps")) {
          ForEach(Array(laps.enumerated()), id: \.offset) { index, lap in
            let length = WatchDistance(value: lap.meters, unit: .meters).formatted
            let time = Duration.seconds(lap.seconds).formatted(.time(pattern: lap.seconds >= 3600
                ? .hourMinuteSecond : .minuteSecond))
            HStack {
              Text("\(index + 1)")
                .foregroundStyle(palette.pause)
                .frame(width: 20, alignment: .leading)
              Text(length)
              Spacer()
              Text(time)
                .monospacedDigit()
            }
            .font(.footnote)
            .told("\(Spoken.named("watch_lap", "\(index + 1)")), \(length), \(time)")
          }
        }
      }
      let splits = analysis.splits
      if !splits.isEmpty {
        Section(L("watch_splits")) {
          SplitsTable(splits: splits, unitMeters: unitMeters, isPedestrian: isPedestrian,
                      maxHeartRate: maxHeartRate)
        }
      }
      ending
    }
    .task(id: summary.id) {
      name = await model.outingName(summary.name, start: summary.track.latLons.first)
    }
    .task(id: summary.id) {
      guard summary.track.coordinates.count > 16 else { return }
      composition = await navigator.composition(of: summary.track, stretchStarts: summary.stretchStarts ?? [])
    }
  }

  /// A centered moving average over `window` (of x) and at most `maxPoints` points: smooth lines, cheap to
  /// draw.
  static func smoothed(_ points: [(Double, Double)], window: Double, maxPoints: Int = 120) -> [(Double, Double)] {
    guard points.count > 2 else { return points }
    var result: [(Double, Double)] = []
    let step = max(points.count / maxPoints, 1)
    var from = 0, to = 0, sum = 0.0
    for index in stride(from: 0, to: points.count, by: step) {
      let x = points[index].0
      while to < points.count, points[to].0 <= x + window / 2 {
        sum += points[to].1
        to += 1
      }
      while from < to, points[from].0 < x - window / 2 {
        sum -= points[from].1
        from += 1
      }
      result.append((x, sum / Double(max(to - from, 1))))
    }
    if let last = points.last, result.last?.0 != last.0 {
      result.append((last.0, result.last?.1 ?? last.1))
    }
    return result
  }

  private func speedChart(most: Double) -> some View {
    let imperial = MapModel.isImperial
    let factor = imperial ? 2.236936 : 3.6
    let points = Self.smoothed(summary.speeds.map { ($0.time / 60, $0.speed * factor) }, window: 0.5)
    return Chart {
      ForEach(points.indices, id: \.self) { index in
        AreaMark(x: .value("min", points[index].0), y: .value("speed", points[index].1))
          .foregroundStyle(.linearGradient(colors: [.cyan.opacity(0.5), .cyan.opacity(0.05)], startPoint: .top,
                                           endPoint: .bottom))
          .interpolationMethod(.catmullRom)
        LineMark(x: .value("min", points[index].0), y: .value("speed", points[index].1))
          .foregroundStyle(.cyan)
          .interpolationMethod(.catmullRom)
      }
      .accessibilityHidden(true)
    }
    .chartXScale(domain: 0 ... WorkoutCharts.minutes(of: summary.samples))
    .chartXAxis { WorkoutCharts.timeAxis(of: summary.samples) }
    .chartYAxis { AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) }
    .frame(height: 80)
    .padding(.top, WorkoutCharts.topPadding)
    .told(Spoken.chart("watch_speed", points.map { $0.1 / factor }, most: most, format: Measurement.speed))
  }

  /// The same end as on Wear OS: just ended, Done first and prominent (Save, as the phone asks when its track
  /// recording stops, saves the way and is done); the way on the map; Delete, which asks once.
  private var ending: some View {
    Section {
      if isJustEnded {
        if offersSaving {
          Button {
            // Where it was recorded and when; as the phone's when the place has no name.
            let place = name ?? ""
            let trackName = place.isEmpty ? summary.start.formatted(date: .long, time: .shortened)
              : "\(place) · \(summary.start.formatted(date: .abbreviated, time: .omitted))"
            library.save(parts: summary.parts, name: trackName)
            WKInterfaceDevice.current().play(.success)
            navigator.arrival = nil
          } label: {
            MarqueeLabel(L("save"), systemImage: "square.and.arrow.down")
              .foregroundStyle(palette.fillText)
          }
          .buttonStyle(.borderedProminent)
          .tint(palette.good)
        } else {
          Button {
            navigator.arrival = nil
          } label: {
            MarqueeLabel(L("done"), systemImage: "checkmark")
              .foregroundStyle(palette.fillText)
          }
          .buttonStyle(.borderedProminent)
          .tint(palette.good)
        }
      }
      if summary.track.latLons.count > 1 {
        Button(L("search_show_on_map")) {
          onShowMap?()
          app.show(summary)
        }
      }
      Button(role: .destructive) {
        isDeleting = true
      } label: {
        MarqueeLabel(L("delete"), systemImage: "trash")
      }
    }
  }

  private func delete() {
    navigator.delete(summary)
    navigator.arrival = nil
    // From the history: back to its list.
    if !isJustEnded, !app.path.isEmpty {
      app.path.removeLast()
    }
  }

  /// Steps a minute over the whole workout, as the fitness apps' average cadence.
  private var cadence: Int? {
    guard let steps = summary.steps, steps > 0, summary.duration > 60 else { return nil }
    return Int((Double(steps) / (summary.duration / 60)).rounded())
  }

  private func value(_ title: String, _ color: Color, _ text: String, spoken: String? = nil) -> some View {
    VStack(alignment: .leading, spacing: 0) {
      RowText([title], font: .systemFont(ofSize: 11))
        .foregroundStyle(color)
      Text(text)
        .font(.system(.body, design: .rounded).monospacedDigit())
        .lineLimit(1)
        .minimumScaleFactor(0.6)
    }
    // The grid would take the title's second line from the value.
    .fixedSize(horizontal: false, vertical: true)
    .told("\(title), \(spoken ?? text)")
  }

  /// Minutes per kilometer or mile, as "12:34 /km".
  static func pace(distance: Double, duration: TimeInterval) -> String? {
    let unit = MapModel.isImperial ? 1609.344 : 1000
    guard distance > 10, duration > 0 else { return nil }
    let seconds = Int((duration / distance * unit).rounded())
    guard seconds < 100 * 60 else { return nil }
    return String(format: "%d:%02d /%@", seconds / 60, seconds % 60, Measurement<UnitLength>.paceUnit)
  }
}

/// The time in each heart rate zone the workout was in, the hardest on top as the fitness apps show them: the
/// zone, its beats a minute by the maximum, a bar of its share and its minutes.
struct HeartRateZones: View {
  let seconds: [Double]
  let maxHeartRate: Double

  static let colors: [Color] = [.blue, .green, .yellow, .orange, .red]
  /// Under the first zone: rest.
  static let restColor = Color.gray

  /// The color of the zone of a heart rate; above the maximum is the last zone.
  static func color(of heartRate: Double, maxHeartRate: Double) -> Color {
    let bounds = WatchWorkoutAnalysis.zoneBounds.map(\.doubleValue)
    guard heartRate >= bounds[0] * maxHeartRate else { return restColor }
    let zone = bounds.dropFirst().firstIndex { heartRate < $0 * maxHeartRate } ?? colors.count
    return color(ofZone: zone)
  }

  /// 1 to 5, 0 below the first.
  static func color(ofZone zone: Int) -> Color {
    zone > 0 ? colors[zone - 1] : restColor
  }

  /// A line's colors by zone from its lowest to its highest heart rate, for a gradient upwards. The colors
  /// blend over a few beats at each zone's start: a line that crosses one is not cut into pieces.
  static func gradient(from low: Double, to high: Double, maxHeartRate: Double) -> Gradient {
    guard high > low else { return Gradient(colors: [color(of: low, maxHeartRate: maxHeartRate)]) }
    let blend = 2.0
    let location = { (heartRate: Double) in min(max((heartRate - low) / (high - low), 0), 1) }
    var stops = [Gradient.Stop(color: color(of: low, maxHeartRate: maxHeartRate), location: 0)]
    for bound in WatchWorkoutAnalysis.zoneBounds.map(\.doubleValue) {
      let start = bound * maxHeartRate
      guard start > low, start < high else { continue }
      stops.append(.init(color: color(of: start - 1, maxHeartRate: maxHeartRate), location: location(start - blend)))
      stops.append(.init(color: color(of: start, maxHeartRate: maxHeartRate), location: location(start + blend)))
    }
    stops.append(.init(color: color(of: high, maxHeartRate: maxHeartRate), location: 1))
    return Gradient(stops: stops)
  }

  var body: some View {
    let bounds = WatchWorkoutAnalysis.zoneBounds.map(\.doubleValue)
    let longest = max(seconds.max() ?? 1, 1)
    VStack(spacing: 4) {
      // Only the zones the workout was in: the empty ones tell nothing.
      ForEach((0 ..< seconds.count).reversed().filter { seconds[$0] > 0 }, id: \.self) { zone in
        // The zones meet: each up to a beat below the next one's start.
        let from = Int((bounds[zone] * maxHeartRate).rounded())
        let to = Int((bounds[zone + 1] * maxHeartRate).rounded()) - (zone + 1 < seconds.count ? 1 : 0)
        let time = Duration.seconds(seconds[zone]).formatted(.time(pattern: seconds[zone] >= 3600
            ? .hourMinuteSecond : .minuteSecond))
        HStack(spacing: 6) {
          Text("\(zone + 1)")
            .font(.footnote.weight(.semibold))
            .foregroundStyle(Self.colors[zone])
            .frame(width: 12)
          VStack(alignment: .leading, spacing: 1) {
            Text("\(from)–\(to)")
              .font(.caption2)
              .foregroundStyle(.secondary)
            GeometryReader { geometry in
              Capsule()
                .fill(Self.colors[zone])
                .frame(width: max(geometry.size.width * seconds[zone] / longest, seconds[zone] > 0 ? 4 : 0))
            }
            .frame(height: 5)
          }
          Text(time)
            .font(.caption2.monospacedDigit())
            .frame(minWidth: 40, alignment: .trailing)
        }
        .told("\(Spoken.named("watch_heart_rate_zone", "\(zone + 1)")), \(Spoken.beats("\(from)–\(to)")), \(time)")
      }
    }
  }
}

/// The splits in one compact table, as Samsung Health's laps: the kilometer (or mile, the rest in its
/// share), its pace or speed and its average heart rate under their symbols; the fastest in orange.
struct SplitsTable: View {
  @Environment(\.palette) private var palette
  let splits: [WatchSplit]
  let unitMeters: Double
  let isPedestrian: Bool
  /// The heart rates in their zones' colors when it is known, red without.
  var maxHeartRate: Double = 0

  var body: some View {
    let hasHeartRate = splits.contains { $0.averageHeartRate != nil }
    Grid(alignment: .trailing, horizontalSpacing: 10, verticalSpacing: 4) {
      GridRow {
        Text(Measurement<UnitLength>.paceUnit)
          .gridColumnAlignment(.leading)
        Image(systemName: isPedestrian ? "stopwatch" : "speedometer")
        if hasHeartRate {
          Image(systemName: "heart.fill")
            .foregroundStyle(palette.heart)
        }
      }
      .font(.caption2)
      .foregroundStyle(.secondary)
      .accessibilityHidden(true)
      ForEach(Array(splits.enumerated()), id: \.offset) { index, split in
        GridRow {
          // The row is one text, of its first cell.
          Text(label(of: split, index: index))
            .foregroundStyle(split.isFastest ? palette.accent : .secondary)
            .accessibilityLabel(words(of: split, index: index))
          Text(value(of: split))
            .foregroundStyle(split.isFastest ? palette.accent : .primary)
            .accessibilityHidden(true)
          if hasHeartRate {
            Text(split.averageHeartRate.map { "\($0.intValue)" } ?? "–")
              .foregroundStyle(split.averageHeartRate.map {
                maxHeartRate > 0 ? HeartRateZones.color(of: $0.doubleValue, maxHeartRate: maxHeartRate) : palette.heart
              } ?? palette.heart)
              .accessibilityHidden(true)
          }
        }
        .font(.footnote.monospacedDigit())
      }
    }
    .frame(maxWidth: .infinity, alignment: .leading)
  }

  /// With the units of the header.
  private func words(of split: WatchSplit, index: Int) -> String {
    let unit = Measurement<UnitLength>.paceUnit
    let pace = value(of: split) + (isPedestrian ? " /\(unit)" : " \(Measurement<UnitSpeed>.speedUnit)")
    return ["\(label(of: split, index: index)) \(unit)", pace, split.averageHeartRate.map { Spoken.heartRate($0.doubleValue) }]
      .compactMap(\.self).joined(separator: ", ")
  }

  /// The split's number, the rest as its share of the unit.
  private func label(of split: WatchSplit, index: Int) -> String {
    split.meters < unitMeters * 0.999 ? (split.meters / unitMeters).formatted(.number.precision(.fractionLength(2)))
      : "\(index + 1)"
  }

  /// The time a unit takes, of the rest too; the speed of a ride.
  private func value(of split: WatchSplit) -> String {
    guard split.meters > 0, split.seconds > 0 else { return "–" }
    guard isPedestrian else {
      let factor = MapModel.isImperial ? 2.236936 : 3.6
      return (split.meters / split.seconds * factor).formatted(.number.precision(.fractionLength(1)))
    }
    let seconds = Int((split.seconds / split.meters * unitMeters).rounded())
    return String(format: "%d:%02d", seconds / 60, seconds % 60)
  }
}

/// What the workout's charts share: the summary's and the live ones.
enum WorkoutCharts {
  /// The top axis label stands half above the plot: room for it inside the card.
  static let topPadding: CGFloat = 6

  /// The charts' time axis: the whole workout, a minute at least.
  static func minutes(of samples: [WorkoutSample]) -> Double {
    max(samples.last?.time ?? 0, 60) / 60
  }

  /// Minutes since the start: whole ones, or the labels of a short workout repeat; three at most.
  static func timeAxis(of samples: [WorkoutSample]) -> some AxisContent {
    let end = minutes(of: samples)
    let steps = [1, 2, 5, 10, 15, 30, 60, 120, 180, 300, 720]
    let step = Double(steps.first { end / Double($0) < 3 } ?? 1440)
    return AxisMarks(values: Array(stride(from: 0, through: end, by: step))) { value in
      let minutes = value.as(Double.self) ?? 0
      AxisGridLine()
      AxisValueLabel(anchor: labelAnchor(at: minutes, of: end)) {
        Text(Duration.seconds(minutes * 60).formattedForRoute)
      }
    }
  }

  /// A label under its line, but for the ends of the axis, where it would be cut.
  static func labelAnchor(at value: Double, of end: Double) -> UnitPoint {
    let share = value / end
    return share < 0.15 ? .topLeading : share > 0.85 ? .topTrailing : .top
  }

  /// Drawn anew only when a sample comes: they come each few seconds, the screen each second.
  static func same(_ lhs: [WorkoutSample], _ rhs: [WorkoutSample]) -> Bool {
    lhs.count == rhs.count && lhs.last?.time == rhs.last?.time
  }
}

/// The heart rate over the workout in the zones' colors when the maximum is known, as the zones under it; red
/// without; its average dashed.
struct WorkoutHeartRateChart: View, Equatable {
  @Environment(\.palette) private var palette
  let samples: [WorkoutSample]
  let average: Double?
  let maximum: Double?
  let maxHeartRate: Double

  static func == (lhs: Self, rhs: Self) -> Bool {
    WorkoutCharts.same(lhs.samples, rhs.samples) && lhs.average == rhs.average && lhs.maximum == rhs.maximum
      && lhs.maxHeartRate == rhs.maxHeartRate
  }

  var body: some View {
    // A minute's average: single readings jump by several beats, the chart shows the trend.
    let points = WorkoutSummaryScreen.smoothed(
      samples.compactMap { sample in sample.heartRate.map { (sample.time / 60, $0) } }, window: 1
    )
    let lowest = points.map(\.1).min() ?? 60
    let highest = points.map(\.1).max() ?? 180
    let hasZones = maxHeartRate > 0
    let color = { (heartRate: Double) in
      hasZones ? HeartRateZones.color(of: heartRate, maxHeartRate: maxHeartRate) : palette.heart
    }
    // One gradient over the line, by height: as cheap to draw as a single color.
    let lineStyle: AnyShapeStyle = hasZones
      ? AnyShapeStyle(LinearGradient(gradient: HeartRateZones.gradient(from: lowest, to: highest,
                                                                       maxHeartRate: maxHeartRate),
                                     startPoint: .bottom, endPoint: .top))
      : AnyShapeStyle(palette.heart)
    return VStack(alignment: .leading, spacing: 2) {
      if let average, let maximum {
        (Text("\(L("watch_average")) ").foregroundColor(.secondary)
          + Text("\(Int(average.rounded()))").foregroundColor(color(average))
          + Text(" · \(L("watch_maximum")) ").foregroundColor(.secondary)
          + Text("\(Int(maximum.rounded()))").foregroundColor(color(maximum)))
          .font(.caption2)
      }
      Chart {
        ForEach(points.indices, id: \.self) { index in
          LineMark(x: .value("min", points[index].0), y: .value("bpm", points[index].1))
            .foregroundStyle(lineStyle)
            .lineStyle(StrokeStyle(lineWidth: 2, lineCap: .round, lineJoin: .round))
            // Through the points without overshooting them, unlike Catmull-Rom.
            .interpolationMethod(.monotone)
        }
        .accessibilityHidden(true)
        if let average {
          RuleMark(y: .value("bpm", average))
            .foregroundStyle(color(average).opacity(0.5))
            .lineStyle(StrokeStyle(lineWidth: 1, dash: [3, 3]))
            .accessibilityHidden(true)
        }
      }
      .chartYScale(domain: (lowest - 10) ... (highest + 10))
      .chartXScale(domain: 0 ... WorkoutCharts.minutes(of: samples))
      .chartXAxis { WorkoutCharts.timeAxis(of: samples) }
      .chartYAxis { AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) }
      .frame(height: 80)
      .padding(.top, WorkoutCharts.topPadding)
    }
    .told(Spoken.chart("watch_heart_rate", points.map(\.1), average: average, most: maximum) {
      Spoken.beats("\(Int($0.rounded()))")
    })
  }
}

/// The heights over the way done, filled green down from the line.
struct WorkoutAltitudeChart: View, Equatable {
  @Environment(\.palette) private var palette
  let samples: [WorkoutSample]

  static func == (lhs: Self, rhs: Self) -> Bool {
    WorkoutCharts.same(lhs.samples, rhs.samples)
  }

  var body: some View {
    // Over 50 m: the heights of GPS and the barometer wander by a few meters.
    let points = WorkoutSummaryScreen.smoothed(
      samples.compactMap { sample in sample.altitude.map { (sample.distance, $0) } }, window: 50
    )
    let low = points.map(\.1).min() ?? 0
    let high = points.map(\.1).max() ?? 0
    let padding = max((high - low) * 0.1, 10)
    let length = max(points.last?.0 ?? 1, 1)
    return Chart {
      ForEach(points.indices, id: \.self) { index in
        AreaMark(x: .value("distance", points[index].0), yStart: .value("low", low - padding),
                 yEnd: .value("altitude", points[index].1))
          .foregroundStyle(.linearGradient(colors: [palette.good.opacity(0.6), palette.good.opacity(0.1)], startPoint: .top,
                                           endPoint: .bottom))
          .interpolationMethod(.catmullRom)
        LineMark(x: .value("distance", points[index].0), y: .value("altitude", points[index].1))
          .foregroundStyle(palette.good)
          .interpolationMethod(.catmullRom)
      }
      .accessibilityHidden(true)
    }
    .chartYScale(domain: (low - padding) ... (high + padding))
    .chartXScale(domain: 0 ... length)
    .chartXAxis {
      AxisMarks(values: .automatic(desiredCount: 3)) { value in
        let meters = value.as(Double.self) ?? 0
        AxisGridLine()
        AxisValueLabel(anchor: WorkoutCharts.labelAnchor(at: meters, of: length)) {
          Text(WatchDistance(value: meters, unit: .meters).formatted)
        }
      }
    }
    .chartYAxis { AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) }
    .frame(height: 80)
    .padding(.top, WorkoutCharts.topPadding)
    .told(Spoken.chart("watch_elevation", points.map(\.1)) { Measurement.altitude(Int($0.rounded())) })
  }
}
