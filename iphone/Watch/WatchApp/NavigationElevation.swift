import Charts
import SwiftUI

/// The elevation chart with the ascent, descent and the lowest and highest points, as on the phone. The line is
/// colored by how steep it is for the way of travel; a blue mark shows the position on a route or the tapped
/// point of a trail. Two taps on the chart put the points A (orange) and B (white) to measure how far and how
/// much up and down it is between them; a third tap starts again, a tap at a point removes both.
struct ElevationView: View {
  @Environment(\.palette) private var palette
  let elevation: WatchElevation
  /// Meters from the start; the trail's tapped point by default.
  var mark: Double?
  /// For the steepness of the line.
  var type = WatchRouteType.pedestrian
  /// The totals (length, ascent, descent, lowest, highest), as planning a way and after it; while on it only the
  /// chart, a tap on it telling of its point.
  var showsTotals = true

  @State private var pointA: Double?
  @State private var pointB: Double?

  private struct Point: Identifiable {
    var id: Int
    var distance: Double
    var altitude: Double
  }

  /// From easy to hard, as the trails' difficulty dots.
  static let slopeColors: [Color] = [.green, Color(red: 0.6, green: 0.85, blue: 0.2), .yellow, .orange, .red]

  var body: some View {
    let points = zip(elevation.distances, elevation.altitudes).enumerated().map { index, pair in
      Point(id: index, distance: pair.0.doubleValue, altitude: pair.1.doubleValue)
    }
    VStack(alignment: .leading, spacing: 6) {
      if showsTotals {
        header
      }
      chart(points)
      if showsTotals {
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
  }

  private var markDistance: Double? {
    mark ?? elevation.entryDistance?.doubleValue
  }

  /// How hard the way is for its activity, as the trails' dots.
  static func difficultyColor(_ elevation: WatchElevation, type: WatchRouteType) -> Color? {
    let grade = type == .bicycle ? elevation.cyclingGrade : elevation.hikingGrade
    return grade > 0 ? slopeColors[min(grade, slopeColors.count) - 1] : nil
  }

  /// The way's length with its difficulty, its ascent and descent.
  private var header: some View {
    // Smaller, then in two lines, rather than cut.
    ViewThatFits(in: .horizontal) {
      HStack(spacing: 4) {
        length
        climbs(dot: "· ")
      }
      ForEach([11, 10, 9], id: \.self) { size in
        HStack(spacing: 4) {
          length
          climbs(dot: "· ")
            .font(.system(size: size))
        }
      }
      VStack(alignment: .leading, spacing: 0) {
        length
        climbs(dot: "")
      }
    }
    .font(.caption2)
    .lineLimit(1)
  }

  private var length: some View {
    HStack(spacing: 4) {
      if let color = Self.difficultyColor(elevation, type: type) {
        Circle()
          .fill(color)
          .frame(width: 7, height: 7)
      }
      if let length = elevation.distances.last?.doubleValue {
        Text(WatchDistance(value: length, unit: .meters).formatted)
          .fixedSize()
      }
    }
  }

  private func climbs(dot: String) -> some View {
    let climbs = "↗ \(Measurement.altitude(elevation.ascent)) ↘ \(Measurement.altitude(elevation.descent))"
    return Text(dot + climbs)
      .foregroundStyle(.secondary)
      .accessibilityLabel(climbs.signsInWords)
  }

  /// A small label on the chart.
  private func tip(_ text: String, _ color: Color) -> some View {
    Text(text)
      .font(.system(size: 11, weight: .semibold))
      .foregroundStyle(color)
      .lineLimit(1)
      .fixedSize()
      .padding(.horizontal, 4)
      .padding(.vertical, 1)
      .background(palette.panel.opacity(0.75), in: Capsule())
      .accessibilityLabel(text.signsInWords)
  }

  /// While on the way, of a tapped point: its height and where it is on the way; ahead, how far and how much up
  /// from the position.
  private func pointTip(_ point: Point, of points: [Point]) -> some View {
    VStack(spacing: 0) {
      let place = "▲ \(Measurement.altitude(Int(point.altitude.rounded()))) · \(WatchDistance(value: point.distance, unit: .meters).formatted)"
      Text(place.dropFirst(2))
        .accessibilityLabel(place.signsInWords)
      if let mark, point.distance > mark {
        let (up, _) = Self.climbs(from: mark, to: point.distance, of: points)
        let ahead = "→ \(WatchDistance(value: point.distance - mark, unit: .meters).formatted)  ↗ \(Measurement.altitude(up))"
        Text(ahead)
          .foregroundStyle(.secondary)
          .accessibilityLabel(ahead.signsInWords)
      }
    }
    .font(.system(size: 11, weight: .semibold).monospacedDigit())
    .foregroundStyle(palette.primaryText)
    .lineLimit(1)
    .fixedSize()
    .padding(.horizontal, 5)
    .padding(.vertical, 2)
    .background(palette.panel.opacity(0.8), in: RoundedRectangle(cornerRadius: 6))
  }

  /// Up and down along the way between two points, in the way's direction whichever was tapped first.
  private static func climbs(from a: Double, to b: Double, of points: [Point]) -> (Int, Int) {
    let low = min(a, b), high = max(a, b)
    var heights = [altitude(at: low, of: points)].compactMap { $0 }
    heights += points.filter { $0.distance > low && $0.distance < high }.map(\.altitude)
    heights += [altitude(at: high, of: points)].compactMap { $0 }
    var up = 0.0, down = 0.0
    for (from, to) in zip(heights, heights.dropFirst()) {
      if to > from {
        up += to - from
      } else {
        down += from - to
      }
    }
    return (Int(up.rounded()), Int(down.rounded()))
  }

  /// The line's colors along the way by how steep it is, the grade taken over a stretch around each point so
  /// that noise in the heights does not flicker.
  private func slopeGradient(_ points: [Point]) -> LinearGradient {
    let total = points.last?.distance ?? 0
    guard total > 0 else {
      return LinearGradient(colors: [Self.slopeColors[0]], startPoint: .leading, endPoint: .trailing)
    }
    let half = max(total / 80, 50)
    let stops = points.map { point in
      let from = max(point.distance - half, 0), to = min(point.distance + half, total)
      let rise = (Self.altitude(at: to, of: points) ?? point.altitude) - (Self.altitude(at: from, of: points) ?? point.altitude)
      let grade = to > from ? rise / (to - from) : 0
      let slope = type == .bicycle ? WatchElevation.cyclingSlopeGrade(grade) : WatchElevation.hikingSlopeGrade(grade)
      return Gradient.Stop(color: Self.slopeColors[min(max(slope, 1), Self.slopeColors.count) - 1],
                           location: point.distance / total)
    }
    return LinearGradient(stops: stops, startPoint: .leading, endPoint: .trailing)
  }

  private func chart(_ points: [Point]) -> some View {
    // Some room above and below, and a flat track does not look steep.
    let padding = max(Double(elevation.maxAltitude - elevation.minAltitude) * 0.1, 10)
    let low = Double(elevation.minAltitude) - padding
    let high = Double(elevation.maxAltitude) + padding
    func point(_ distance: Double?, id: Int) -> Point? {
      distance.flatMap { distance in Self.altitude(at: distance, of: points).map { Point(id: id, distance: distance, altitude: $0) } }
    }
    let markPoint = point(markDistance, id: -1)
    let points2 = [(point(pointA, id: -2), Color.orange), (point(pointB, id: -3), Color.white)]
    let gradient = slopeGradient(points)
    return Chart {
      // One line, colored along the way by steepness, and a fill under it.
      ForEach(points) { point in
        AreaMark(x: .value("distance", point.distance), yStart: .value("low", low),
                 yEnd: .value("altitude", point.altitude))
          .foregroundStyle(.linearGradient(colors: [palette.primaryText.opacity(0.25), palette.primaryText.opacity(0.03)], startPoint: .top,
                                           endPoint: .bottom))
          .interpolationMethod(.monotone)
      }
      .accessibilityHidden(true)
      ForEach(points) { point in
        LineMark(x: .value("distance", point.distance), y: .value("altitude", point.altitude))
          .foregroundStyle(gradient)
          .lineStyle(StrokeStyle(lineWidth: 2.5, lineCap: .round, lineJoin: .round))
          .interpolationMethod(.monotone)
      }
      .accessibilityHidden(true)
      if let markPoint {
        RuleMark(x: .value("distance", markPoint.distance))
          .foregroundStyle(.blue.opacity(0.6))
          .lineStyle(StrokeStyle(lineWidth: 1))
          .accessibilityHidden(true)
        PointMark(x: .value("distance", markPoint.distance), y: .value("altitude", markPoint.altitude))
          .foregroundStyle(.blue)
          .symbolSize(40)
          .accessibilityHidden(true)
      }
      ForEach(points2.compactMap { pair in pair.0.map { ($0, pair.1) } }, id: \.0.id) { point, color in
        RuleMark(x: .value("distance", point.distance))
          .foregroundStyle(color.opacity(0.7))
          .lineStyle(StrokeStyle(lineWidth: 1))
        PointMark(x: .value("distance", point.distance), y: .value("altitude", point.altitude))
          .foregroundStyle(color)
          .symbolSize(30)
          .annotation(position: .top, spacing: 2,
                      overflowResolution: .init(x: .fit(to: .chart), y: .fit(to: .chart))) {
            if showsTotals {
              tip(Measurement.altitude(Int(point.altitude.rounded())), color)
            } else {
              pointTip(point, of: points)
            }
          }
      }
      // Between A and B along the bottom, in place of the distance labels: how far, and how much up and
      // down along the way.
      if let pointA, let pointB {
        let (up, down) = Self.climbs(from: pointA, to: pointB, of: points)
        RuleMark(xStart: .value("A", min(pointA, pointB)), xEnd: .value("B", max(pointA, pointB)),
                 y: .value("bottom", low))
          .foregroundStyle(palette.primaryText.opacity(0.8))
          .lineStyle(StrokeStyle(lineWidth: 2, lineCap: .round))
          .annotation(position: .bottom, spacing: 1,
                      overflowResolution: .init(x: .fit(to: .chart), y: .disabled)) {
            tip("↔ \(WatchDistance(value: abs(pointB - pointA), unit: .meters).formatted)  ↗ \(Measurement.altitude(up)) ↘ \(Measurement.altitude(down))",
                palette.primaryText)
          }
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
            let near = [pointA, pointB].compactMap { $0 }.contains { shown in
              proxy.position(forX: shown).map { abs($0 - x) < 12 } ?? false
            }
            // A tap at a point removes both; otherwise A, then B, then A again.
            if near {
              pointA = nil
              pointB = nil
              return
            }
            let distance = proxy.value(atX: x, as: Double.self).map { max($0, 0) }
            // While on the way one point at a time, told by its tip.
            if !showsTotals || pointA == nil || pointB != nil {
              pointA = distance
              pointB = nil
            } else {
              pointB = distance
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
            // Kept, not removed, under the measure: its room stays and the chart does not move.
            Text(WatchDistance(value: meters, unit: .meters).formatted)
              .opacity(pointA != nil && pointB != nil ? 0 : 1)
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
    .frame(height: showsTotals ? 100 : 130)
    .told(Spoken.chart("watch_elevation", [elevation.minAltitude, elevation.maxAltitude].map(Double.init)) {
      Measurement.altitude(Int($0))
    })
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
      // One size for all four, not each shrunk on its own.
      Text(title)
        .font(.system(size: 9))
        .foregroundStyle(.secondary)
        .fixedSize()
      Label(Measurement.altitude(meters), systemImage: image)
        .font(.system(size: 12))
        .fixedSize()
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .told("\(title), \(Measurement.altitude(meters))")
  }
}
