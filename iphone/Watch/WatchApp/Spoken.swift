import SwiftUI

/// What VoiceOver says where the screen shows less than it, one rule with Wear OS (Spoken.kt): a number with what it is
/// and its unit, never a sign by its name.
enum Spoken {
  /// A name and its value: "Distance 1.2 km".
  static func named(_ key: String, _ value: String) -> String {
    "\(L(key)) \(value)"
  }

  /// A heart rate with its unit, which the screen leaves to the heart beside it.
  static func beats(_ value: String) -> String {
    "\(value) \(L("watch_beats_per_minute"))"
  }

  static func heartRate(_ value: Double) -> String {
    named("watch_heart_rate", beats("\(Int(value.rounded()))"))
  }

  /// A chart in one text, in place of its points and axes: its name, the average where it is told, the least and the
  /// most of its [values]; the [most] known better than from the drawn line, which is smoothed. The marks themselves are
  /// hidden: the system tells them by the code's names of the axes.
  static func chart(_ key: String, _ values: [Double], average: Double? = nil, most: Double? = nil,
                    format: (Double) -> String) -> String {
    let figures = [("watch_average", average), ("watch_told_minimum", values.min()),
                   ("watch_told_maximum", most ?? values.max())]
    return ([L(key)] + figures.compactMap { name, value in value.map { named(name, format($0)) } })
      .joined(separator: ", ")
  }

  /// The facts of a place: what it is, how far and how high.
  static func placeFacts(types: String?, distance: String?, elevation: Double?) -> String {
    [types, distance.map { named("placepage_distance", $0) },
     elevation.map { named("watch_elevation", Measurement.altitude(Int($0.rounded()))) }]
      .compactMap(\.self).joined(separator: ", ")
  }

  fileprivate static let marks = CharacterSet(charactersIn: "•↗↘▲→↔")
  fileprivate static let signs = [("↗", "elevation_profile_ascent"), ("↘", "elevation_profile_descent"),
                                  ("▲", "watch_elevation"), ("→", "placepage_distance"), ("↔", "placepage_distance")]
}

extension String {
  /// The signs of a shown text in words: "4.2 km • ↗ 202 m" as "4.2 km, Ascent 202 m".
  var signsInWords: String {
    guard rangeOfCharacter(from: Spoken.marks) != nil || contains("  ") else { return self }
    var words = replacingOccurrences(of: " • | {2,}", with: ", ", options: .regularExpression)
      .replacingOccurrences(of: "(?<=[^ ,]) (?=[↗↘▲→↔] )", with: ", ", options: .regularExpression)
    for (sign, key) in Spoken.signs {
      words = words.replacingOccurrences(of: "\(sign) ", with: "\(L(key)) ")
    }
    return words
  }
}

extension WatchTurn {
  private static let locale = VoiceGuide.voiceLocale()

  /// The turn in the voice's words, as on Wear OS: "Turn left."
  func words(roundaboutExit: Int?) -> String {
    WatchRouter.text(turn: rawValue, roundaboutExit: roundaboutExit ?? 0, locale: Self.locale)
  }
}

extension View {
  /// One text, in place of what is inside: its bare numbers and signs. Framed as seen: a running line inside is wider
  /// than the screen.
  func told(_ text: String) -> some View {
    accessibilityElement(children: .ignore).accessibilityLabel(text).contentShape(.accessibility, Rectangle())
  }
}

/// The map itself: the crown and the fingers are VoiceOver's, what they do on the map is in its actions, as on Wear OS.
struct SpokenMap: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    Color.clear
      .allowsHitTesting(false)
      .told(L("map"))
      .accessibilityAction(named: L("zoom_in"), model.zoomIn)
      .accessibilityAction(named: L("zoom_out"), model.zoomOut)
      .accessibilityAction(named: L("watch_pick_point"), app.startPicking)
      .accessibilityActions {
        ForEach(Array(navigator.otherWays.found.enumerated()), id: \.offset) { index, way in
          Button(way.spoken) { app.chooseOtherWay(index) }
        }
      }
  }
}
