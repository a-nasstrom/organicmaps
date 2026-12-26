import SwiftUI

/// A screen of tiles as the workout's summary cards: two by two (one a row with the large font), each its title
/// and sign in its color over a large value; holding a tile changes it.
struct MetricTiles: View {
  @Environment(\.palette) private var palette
  let values: [MetricValue]
  let isLarge: Bool
  let onHold: (Int) -> Void

  var body: some View {
    let columns = isLarge ? 1 : 2
    let rows = stride(from: 0, to: values.count, by: columns).map { Array($0 ..< min($0 + columns, values.count)) }
    VStack(spacing: 6) {
      ForEach(rows, id: \.self) { row in
        HStack(spacing: 6) {
          ForEach(row, id: \.self) { index in
            tile(values[index])
              .onLongPressGesture { onHold(index) }
              .told("\(values[index].title), \(values[index].spoken)")
              .accessibilityAction(named: L("watch_show_here")) { onHold(index) }
          }
          // A last tile alone keeps its width.
          if row.count < columns {
            Color.clear
          }
        }
      }
    }
  }

  private func tile(_ value: MetricValue) -> some View {
    VStack(alignment: .leading, spacing: 2) {
      // A long title first in a smaller size, as on Wear OS, then runs in its line as every label of the app.
      HStack(spacing: 4) {
        Image(systemName: value.image)
        MarqueeText(text: value.title, fitScale: 0.75)
      }
      .font(.system(size: isLarge ? 14 : 11, weight: .medium))
      .foregroundStyle(value.color)
      Spacer(minLength: 0)
      Text(value.text)
        .font(.system(size: isLarge ? 36 : 22, weight: .semibold, design: .rounded).monospacedDigit())
        .lineLimit(1)
        .minimumScaleFactor(0.5)
    }
    .padding(.horizontal, 8)
    .padding(.vertical, 6)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
    .background(palette.cardSurface, in: RoundedRectangle(cornerRadius: 14))
    .contentShape(RoundedRectangle(cornerRadius: 14))
  }
}

/// A field's title, its sign and color, and its value as shown.
struct MetricValue {
  let title: String
  let image: String
  let color: Color
  let text: String
  /// For VoiceOver: with the unit the screen leaves out.
  let spoken: String

  init(_ title: String, _ image: String, _ color: Color, _ text: String, spoken: String? = nil) {
    self.title = title
    self.image = image
    self.color = color
    self.text = text
    self.spoken = spoken ?? text
  }
}

extension WatchMetric {
  /// As the field is titled on the pages and in the choices.
  var title: String {
    switch self {
    case .elapsedTime: L("watch_elapsed_time")
    case .distance: L("placepage_distance")
    case .currentPace: L("watch_pace")
    case .averagePace: L("watch_average_pace")
    case .currentSpeed: L("watch_speed")
    case .averageSpeed: L("watch_average_speed")
    case .heartRate: L("watch_heart_rate")
    case .heartRateZone: L("watch_heart_rate_zone")
    case .ascent: L("elevation_profile_ascent")
    case .altitude: L("watch_elevation")
    case .energy: L("watch_active_energy")
    case .steps: L("watch_steps")
    case .remainingDistance: L("watch_distance_left")
    case .remainingTime: L("watch_time_left")
    case .arrival: L("watch_arrival")
    case .clockTime: L("watch_time_now")
    case .timeToSunset: L("watch_time_to_sunset")
    case .remainingAscent: L("elevation_profile_ascent")
    @unknown default: ""
    }
  }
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
  /// The short unit of speed of the app's strings, as on Wear OS: the system's own is "km/hour" in English.
  static var speedUnit: String {
    L(MapModel.isImperial ? "miles_per_hour" : "kilometers_per_hour")
  }

  /// In km/h or mph, as the user's units.
  static func speed(_ metersPerSecond: Double) -> String {
    let value = Measurement<UnitSpeed>(value: metersPerSecond, unit: .metersPerSecond)
      .converted(to: MapModel.isImperial ? .milesPerHour : .kilometersPerHour).value
    return "\(value.formatted(.number.precision(.fractionLength(1)))) \(speedUnit)"
  }
}

extension Measurement where UnitType == UnitLength {
  /// The unit a pace and the splits are told by: "km" or "mi", as the core writes the distances.
  static var paceUnit: String {
    L(MapModel.isImperial ? "mi" : "km")
  }

  /// A height in meters, in the user's units; the core's text, as in the panel and on Wear OS.
  static func altitude(_ meters: Int) -> String {
    WatchSidePanel.text(climb: Double(meters))
  }
}
