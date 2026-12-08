import Charts
import CoreLocation
import os
import SwiftUI
import WatchKit

/// A point of a navigation's workout, recorded every few seconds for its charts.
struct WorkoutSample: Codable {
  /// Seconds since the start.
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

  var duration: TimeInterval { end.timeIntervalSince(start) }
  var type: WatchRouteType { WatchRouteType(rawValue: routeType) ?? .pedestrian }

  /// The climbing and descending along the recorded heights, as the phone counts them: changes under 5 m
  /// are noise.
  static func climbs(of samples: [WorkoutSample]) -> (ascent: Int, descent: Int)? {
    let altitudes = samples.compactMap(\.altitude)
    guard var reference = altitudes.first, altitudes.count > 1 else { return nil }
    let threshold = 5.0
    var ascent = 0.0, descent = 0.0
    for altitude in altitudes.dropFirst() where abs(altitude - reference) > threshold {
      if altitude > reference {
        ascent += altitude - reference
      } else {
        descent += reference - altitude
      }
      reference = altitude
    }
    return (Int(ascent.rounded()), Int(descent.rounded()))
  }

  /// The time of each whole kilometer or mile and of the rest, as the Fitness app's splits.
  func splits(unitMeters: Double) -> [(distance: Double, duration: TimeInterval)] {
    guard unitMeters > 0, let last = samples.last, last.distance > 0 else { return [] }
    var result: [(Double, TimeInterval)] = []
    var previousTime = 0.0
    var previousDistance = 0.0
    var mark = unitMeters
    for (from, to) in zip(samples, samples.dropFirst()) {
      while to.distance >= mark, to.distance > from.distance {
        let t = from.time + (to.time - from.time) * (mark - from.distance) / (to.distance - from.distance)
        result.append((unitMeters, t - previousTime))
        previousTime = t
        previousDistance = mark
        mark += unitMeters
      }
    }
    // The rest, when it is not a few steps.
    let rest = last.distance - previousDistance
    if rest > unitMeters * 0.05 {
      result.append((rest, last.time - previousTime))
    }
    return result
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
    kept.track = WatchPolyline(latLons: Self.thinned(track.latLons, to: Self.maxKeptPoints))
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
  var systemImage: String {
    switch self {
    case .bicycle: "bicycle"
    case .car: "car.fill"
    default: "figure.walk"
    }
  }

  /// Of its workouts in the lists, as the Fitness app colors them by activity.
  var color: Color {
    switch self {
    case .bicycle: .purple
    case .car: .blue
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
          Text(L("search_not_found"))
            .foregroundStyle(.secondary)
        }
        ForEach(history) { summary in
          NavigationLink(value: Screen.navigation(summary.id)) {
            NavigationRow(summary: summary)
          }
          .swipeActions {
            Button(role: .destructive) {
              navigator.delete(summary)
            } label: {
              Label(L("delete"), systemImage: "trash")
            }
          }
        }
      } else {
        ProgressView()
          .frame(maxWidth: .infinity)
      }
    }
    .navigationTitle(L("watch_workouts"))
  }
}

private struct NavigationRow: View {
  let summary: WorkoutSummary

  var body: some View {
    HStack(spacing: 8) {
      RouteThumbnail(lines: [summary.track.latLons], color: summary.type.color)
      VStack(alignment: .leading, spacing: 1) {
        HStack(spacing: 3) {
          Image(systemName: summary.type.systemImage)
            .foregroundStyle(summary.type.color)
          Text(summary.name.isEmpty ? L("watch_workout") : summary.name)
        }
        .font(.footnote.weight(.semibold))
        Text(summary.start.formatted(date: .abbreviated, time: .shortened))
          .font(.caption2)
          .foregroundStyle(.secondary)
        HStack(spacing: 4) {
          Text(details)
          if let heartRate = summary.averageHeartRate {
            Text("\(Image(systemName: "heart.fill"))\(Int(heartRate.rounded()))")
              .foregroundStyle(.red)
          }
        }
        .font(.caption2)
        .foregroundStyle(.secondary)
      }
      .lineLimit(1)
      .minimumScaleFactor(0.7)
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

/// Records the samples of a navigation's workout.
struct WorkoutRecorder {
  private(set) var samples: [WorkoutSample] = []
  private(set) var latLons: [(Double, Double)] = []
  private var lastTime = -Double.infinity
  private var lastDistance = -Double.infinity

  /// About a sample each few seconds; a long navigation keeps every other one.
  private static let interval = 5.0
  private static let minDistance = 25.0
  private static let maxCount = 2000

  mutating func add(_ sample: WorkoutSample, at coordinate: CLLocationCoordinate2D?, force: Bool = false) {
    guard force || sample.time - lastTime >= Self.interval || sample.distance - lastDistance >= Self.minDistance
    else { return }
    lastTime = sample.time
    lastDistance = sample.distance
    samples.append(sample)
    if let coordinate {
      latLons.append((coordinate.latitude, coordinate.longitude))
    }
    if samples.count > Self.maxCount {
      samples = samples.enumerated().filter { $0.offset % 2 == 0 || $0.offset == samples.count - 1 }.map(\.element)
    }
    if latLons.count > Self.maxCount {
      latLons = latLons.enumerated().filter { $0.offset % 2 == 0 || $0.offset == latLons.count - 1 }.map(\.element)
    }
  }
}

/// The summary of a navigation, as the Fitness app shows a workout: the totals, the heart rate, speed and
/// elevation charts, the splits and the way on the map.
struct WorkoutSummaryScreen: View {
  let summary: WorkoutSummary
  /// Closes the screen before the map shows the way.
  var onShowMap: (() -> Void)?
  /// A track recording just ended: its way is saved as a track, or deleted, as the phone asks.
  var offersSaving = false
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var navigator: Navigator
  @State private var isSaved = false
  @State private var isDeleting = false

  var body: some View {
    let isPedestrian = summary.type == .pedestrian
    List {
      // The water lock stays after the workout until the Digital Crown is turned, as watchOS keeps it.
      if WKInterfaceDevice.current().isWaterLockEnabled {
        Label(L("watch_water_lock_hint"), systemImage: "drop.fill")
          .font(.footnote)
          .foregroundStyle(.cyan)
      }
      if offersSaving, !isSaved {
        saving
      }
      Section {
        VStack(alignment: .leading, spacing: 4) {
          Label(L(summary.reached ? "trip_finished"
                  : offersSaving ? "track_recording_title" : "watch_navigation_stopped"),
          systemImage: summary.reached ? "flag.checkered" : offersSaving ? "record.circle" : "stop.circle")
            .font(.headline)
            .foregroundStyle(summary.reached ? .green : .orange)
            .fixedSize(horizontal: false, vertical: true)
          if !summary.name.isEmpty {
            Text(summary.name)
              .font(.footnote)
          }
          Text("\(summary.start.formatted(date: .abbreviated, time: .shortened))–\(summary.end.formatted(date: .omitted, time: .shortened))")
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      Section {
        Grid(alignment: .leading, horizontalSpacing: 10, verticalSpacing: 6) {
          GridRow {
            value(L("watch_elapsed_time"), .yellow, Duration.seconds(summary.duration).formattedForRoute)
            value(L("placepage_distance"), .green, WatchDistance(value: summary.distanceMeters, unit: .meters).formatted)
          }
          GridRow {
            if isPedestrian {
              value(L("watch_average_pace"), .cyan, Self.pace(distance: summary.distanceMeters,
                                                              duration: summary.duration) ?? "–")
            } else {
              value(L("watch_average_speed"), .cyan, summary.duration > 0
                ? Measurement.speed(summary.distanceMeters / summary.duration) : "–")
            }
            value(L("watch_heart_rate"), .red, summary.averageHeartRate.map { "\(Int($0.rounded()))" } ?? "–")
          }
          GridRow {
            value(L("elevation_profile_ascent"), .green, summary.ascentMeters.map(Measurement.altitude) ?? "–")
            value(L("elevation_profile_descent"), .green, summary.descentMeters.map(Measurement.altitude) ?? "–")
          }
          GridRow {
            value(L("watch_steps"), .orange, summary.steps.map { $0.formatted() } ?? "–")
            value(L("watch_active_energy"), .pink, summary.energyKcal.map(Measurement.energy) ?? "–")
          }
        }
      }
      if summary.samples.contains(where: { $0.heartRate != nil }) {
        Section(L("watch_heart_rate")) {
          heartRateChart
        }
      }
      if summary.speeds.count > 1 {
        Section("\(L("watch_speed")), \((MapModel.isImperial ? UnitSpeed.milesPerHour : UnitSpeed.kilometersPerHour).symbol)") {
          speedChart
        }
      }
      if summary.samples.filter({ $0.altitude != nil }).count > 1 {
        Section(L("watch_elevation")) {
          elevationChart
        }
      }
      let splits = summary.splits(unitMeters: MapModel.isImperial ? 1609.344 : 1000)
      if !splits.isEmpty {
        Section(L("watch_splits")) {
          ForEach(Array(splits.enumerated()), id: \.offset) { index, split in
            HStack {
              Text(index + 1 == splits.count && split.distance < (MapModel.isImperial ? 1609 : 999)
                ? WatchDistance(value: split.distance, unit: .meters).formatted : "\(index + 1)")
                .foregroundStyle(.secondary)
              Spacer()
              Text(Duration.seconds(split.duration).formatted(.time(pattern: split.duration >= 3600
                  ? .hourMinuteSecond : .minuteSecond)))
                .monospacedDigit()
              Text(isPedestrian ? Self.pace(distance: split.distance, duration: split.duration) ?? ""
                : Measurement.speed(split.distance / max(split.duration, 1)))
                .font(.caption2)
                .foregroundStyle(.cyan)
                .frame(minWidth: 56, alignment: .trailing)
            }
            .font(.footnote)
            .lineLimit(1)
            .minimumScaleFactor(0.7)
          }
        }
      }
      if summary.track.latLons.count > 1 {
        Section {
          Button(L("search_show_on_map")) {
            onShowMap?()
            app.show(summary.track)
          }
        }
      }
    }
  }

  private var heartRateChart: some View {
    let points = summary.samples.compactMap { sample in sample.heartRate.map { (sample.time / 60, $0) } }
    let low = (points.map(\.1).min() ?? 60) - 10
    let high = (points.map(\.1).max() ?? 180) + 10
    return VStack(alignment: .leading, spacing: 2) {
      if let average = summary.averageHeartRate, let max = summary.maxHeartRate {
        Text("\(L("watch_average")) \(Int(average.rounded())) · \(L("watch_maximum")) \(Int(max.rounded()))")
          .font(.caption2)
          .foregroundStyle(.red)
      }
      Chart {
        ForEach(points.indices, id: \.self) { index in
          LineMark(x: .value("min", points[index].0), y: .value("bpm", points[index].1))
            .foregroundStyle(.red)
            .interpolationMethod(.catmullRom)
        }
        if let average = summary.averageHeartRate {
          RuleMark(y: .value("bpm", average))
            .foregroundStyle(.red.opacity(0.5))
            .lineStyle(StrokeStyle(lineWidth: 1, dash: [3, 3]))
        }
      }
      .chartYScale(domain: low ... high)
      .chartXScale(domain: 0 ... minutes)
      .chartXAxis { timeAxis }
      .chartYAxis { AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) }
      .frame(height: 80)
    }
  }

  private var speedChart: some View {
    let imperial = MapModel.isImperial
    let factor = imperial ? 2.236936 : 3.6
    let points = summary.speeds.map { ($0.time / 60, $0.speed * factor) }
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
    }
    .chartXScale(domain: 0 ... minutes)
    .chartXAxis { timeAxis }
    .chartYAxis { AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) }
    .frame(height: 80)
  }

  /// The charts' time axis: the whole workout.
  private var minutes: Double {
    max(summary.samples.last?.time ?? 0, 60) / 60
  }

  private var elevationChart: some View {
    let points = summary.samples.compactMap { sample in sample.altitude.map { (sample.distance, $0) } }
    let low = points.map(\.1).min() ?? 0
    let high = points.map(\.1).max() ?? 0
    let padding = max((high - low) * 0.1, 10)
    return Chart {
      ForEach(points.indices, id: \.self) { index in
        AreaMark(x: .value("distance", points[index].0), yStart: .value("low", low - padding),
                 yEnd: .value("altitude", points[index].1))
          .foregroundStyle(.linearGradient(colors: [.green.opacity(0.6), .green.opacity(0.1)], startPoint: .top,
                                           endPoint: .bottom))
        LineMark(x: .value("distance", points[index].0), y: .value("altitude", points[index].1))
          .foregroundStyle(.green)
      }
    }
    .chartYScale(domain: (low - padding) ... (high + padding))
    .chartXScale(domain: 0 ... max(points.last?.0 ?? 1, 1))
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
    .chartYAxis { AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) }
    .frame(height: 80)
  }

  /// Minutes since the start.
  private var timeAxis: some AxisContent {
    AxisMarks(values: .automatic(desiredCount: 3)) { value in
      AxisGridLine()
      AxisValueLabel {
        if let minutes = value.as(Double.self) {
          Text(Duration.seconds(minutes * 60).formattedForRoute)
        }
      }
    }
  }

  /// Save or delete the recorded way, as the phone does when its track recording stops.
  private var saving: some View {
    Section {
      Group {
        Button {
          // The phone's name of a recorded track: when it was recorded.
          let name = summary.start.formatted(date: .long, time: .shortened)
          library.save(track: summary.track, name: name)
          WKInterfaceDevice.current().play(.success)
          isSaved = true
        } label: {
          Label(L("save"), systemImage: "square.and.arrow.down")
        }
        .tint(.green)
        Button(role: .destructive) {
          isDeleting = true
        } label: {
          Label(L("delete"), systemImage: "trash")
        }
        .confirmationDialog(L("placepage_delete_track_confirmation_alert_message"), isPresented: $isDeleting) {
          Button(L("delete"), role: .destructive) {
            navigator.delete(summary)
            navigator.arrival = nil
          }
        }
      }
    }
  }

  private func value(_ title: String, _ color: Color, _ text: String) -> some View {
    VStack(alignment: .leading, spacing: 0) {
      Text(title)
        .font(.system(size: 11))
        .foregroundStyle(color)
      Text(text)
        .font(.system(.body, design: .rounded).monospacedDigit())
    }
    .lineLimit(1)
    .minimumScaleFactor(0.6)
  }

  /// Minutes per kilometer or mile, as "12:34 /km".
  static func pace(distance: Double, duration: TimeInterval) -> String? {
    let imperial = MapModel.isImperial
    let unit = imperial ? 1609.344 : 1000
    guard distance > 10, duration > 0 else { return nil }
    let seconds = Int((duration / distance * unit).rounded())
    guard seconds < 100 * 60 else { return nil }
    // The unit in the user's language, as "км".
    let formatter = MeasurementFormatter()
    formatter.unitStyle = .short
    let symbol = formatter.string(from: imperial ? UnitLength.miles : UnitLength.kilometers)
    return String(format: "%d:%02d /%@", seconds / 60, seconds % 60, symbol)
  }
}
