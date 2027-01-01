import SwiftUI

/// The other ways of the route planned (wearable::OtherWays), as OtherWays on Wear OS: looked for only when asked.
struct OtherWays: Equatable {
  /// Two at most.
  var found: [WatchOtherWay] = []
  var isSearching = false
  /// None is left to look for.
  var isSearched = false
  /// That there are none: for a moment.
  var tellsNone = false

  /// What the route's card tells in place of its climb and time.
  var line: String? {
    isSearching ? L("watch_other_ways_search") : tellsNone ? L("watch_other_ways_none") : nil
  }
}

extension WatchOtherWay {
  /// Than the route: "+9 min", "−15 min".
  var label: String {
    WatchSidePanel.text(signed: (moreMinutes > 0 ? "+" : moreMinutes < 0 ? "−" : "") + duration)
  }

  /// "Other way, 9 min longer".
  var spoken: String {
    let key = moreMinutes > 0 ? "watch_other_way_longer" : moreMinutes < 0 ? "watch_other_way_shorter"
      : "watch_other_way_same"
    return String(format: L(key), duration)
  }

  private var duration: String {
    Duration.seconds(abs(moreMinutes) * 60).formattedForRoute
  }
}

extension AppModel {
  /// More round trips were found with the planned one: they are its other ways.
  private var hasOtherLoops: Bool {
    guard let loop = navigator.loop, let loops = foundLoops?.loops else { return false }
    return loops.count > 1 && loops.contains(loop)
  }

  var mayShowOtherWays: Bool {
    navigator.phase == .preview && (hasOtherLoops || navigator.mayHaveOtherWays)
  }

  /// The whole route on the map, where they come; those of a round trip are in its list.
  func showOtherWays() {
    if hasOtherLoops {
      if path.dropLast().last == .loop {
        path.removeLast()
      } else {
        path = [.loop]
      }
      return
    }
    showWholeRoute()
    navigator.findOtherWays()
  }

  /// The card is the route's own again.
  func chooseOtherWay(_ index: Int) {
    selection = nil
    trailPreview = nil
    navigator.chooseOtherWay(index)
  }
}
