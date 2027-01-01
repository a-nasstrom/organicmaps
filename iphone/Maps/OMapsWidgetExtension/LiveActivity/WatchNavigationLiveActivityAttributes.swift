import ActivityKit

/// The iPhone's navigation that is sent to the watch: its next turn in the watch's Smart Stack and on the iPhone's lock
/// screen. The watch app's Info.plist names this type (`WKSupportsLiveActivityLaunchAttributeTypes`).
/// From iOS 18 on, which brings it to the watch.
@available(iOS 18.0, *)
struct WatchNavigationLiveActivityAttributes: ActivityAttributes {
  typealias ContentState = WatchNavigationTile
}

/// What is shown, in texts ready to draw: an update goes out only when one of them changes. Without the destination's
/// name: others see the lock screen.
struct WatchNavigationTile: Codable, Hashable {
  /// A number and its unit, apart: they are drawn in two sizes.
  struct Value: Codable, Hashable {
    let number: String
    var unit = ""
  }

  /// The finish also while no turn is known: then the large number is what is left.
  let turn: WatchTurn
  var roundaboutExit: Int?
  /// The turn in words, for VoiceOver and the alert.
  var turnName = ""
  /// To the turn.
  let distance: Value
  var street: String?
  /// nil when the large number tells it.
  var left: Value?
  /// The time of arrival.
  var arrival: String?
}
