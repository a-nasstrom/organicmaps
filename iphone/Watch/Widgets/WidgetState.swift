import Foundation

/// What the widgets tell of an outing, as FaceContent on Wear OS. The system takes a new content late, some tens of
/// times a day, so only what stays true meanwhile: the arrival, not what is left nor the next turn.
enum WidgetContent: Codable, Equatable {
  struct Route: Codable, Equatable {
    /// The finish's, a round trip's title; empty for a place without one.
    var name: String
    var arrival: Date
    var words: ArrivalWords
    /// Of the route, from 0 to 1.
    var done: Double
    /// By the user: the arrival is not known then.
    var isPaused = false
  }

  case rest
  /// Only its sign: the way done would be late.
  case recording(isRide: Bool)
  case route(Route)

  private static let arrivalMinutes = 2
  /// A steady arrival would leave the ring where it was.
  private static let doneStep = 0.05

  /// To be told in place of `shown`: a start, an end, a pause, another route at once, the rest when it `isTime`.
  func isDue(after shown: WidgetContent, isTime: Bool) -> Bool {
    guard case .route(let new) = self, case .route(let old) = shown, new.name == old.name,
          new.isPaused == old.isPaused else { return self != shown }
    guard isTime else { return false }
    let isOther = abs(Self.minute(new.arrival) - Self.minute(old.arrival)) >= Self.arrivalMinutes
    return (isOther && !new.isPaused) || abs(new.done - old.done) >= Self.doneStep
  }

  private static func minute(_ date: Date) -> Int {
    Int((date.timeIntervalSince1970 / 60).rounded(.down))
  }
}

/// The arrival in the watch's 12 or 24 hours, without AM and PM.
struct ArrivalWords: Codable, Equatable {
  /// For a round place, seven characters at most: "12:50+1".
  var short: String
  /// "Sun 12:50".
  var long: String

  init(_ arrival: Date, daysAfterToday: Int, locale: Locale = .autoupdatingCurrent, timeZone: TimeZone = .current) {
    var time = Date.FormatStyle(locale: locale, timeZone: timeZone)
    time = time.hour(.defaultDigits(amPM: .omitted)).minute()
    short = arrival.formatted(time)
    long = short
    if daysAfterToday > 0 {
      let weekday = Date.FormatStyle(locale: locale, timeZone: timeZone).weekday(.abbreviated)
      long = arrival.formatted(weekday) + " " + short
      short += "+\(daysAfterToday)"
    }
  }
}

/// What the app wrote for the widgets, in the group's defaults: the extension has neither the core nor the maps.
struct WidgetState: Codable, Equatable {
  /// How long a content is shown without a newer one: not longer after the system killed the app. Much longer than
  /// `keepSeconds`: on a rest no position comes, and the workout's timer stands while the watch sleeps.
  static let validSeconds = 3600.0
  static let keepSeconds = 600.0
  /// The system takes some tens of new contents a day for each widget.
  static let stepSeconds = 300.0

  private static let key = "WidgetState"
  /// Of the app and its extension, whose id is the app's with a word after it.
  private static let defaults: UserDefaults? = {
    var id = Bundle.main.bundleIdentifier ?? ""
    if id.hasSuffix(".widgets") {
      id.removeLast(".widgets".count)
    }
    return UserDefaults(suiteName: "group." + id)
  }()

  var content = WidgetContent.rest
  var writtenAt = Date.distantPast

  static func load() -> WidgetState {
    defaults?.data(forKey: key).flatMap { try? JSONDecoder().decode(WidgetState.self, from: $0) } ?? WidgetState()
  }

  func save() {
    Self.defaults?.set(try? JSONEncoder().encode(self), forKey: Self.key)
  }

  /// Whether `new` is to be told now. `isResumed`: a pause of any kind is over, the arrival moved on meanwhile.
  func isDue(_ new: WidgetContent, at now: Date, isResumed: Bool) -> Bool {
    let seconds = now.timeIntervalSince(writtenAt)
    let isKept = new != .rest && seconds >= Self.keepSeconds
    return isKept || new.isDue(after: content, isTime: isResumed || seconds >= Self.stepSeconds)
  }

  /// What is shown from `now` on: the content, and the rest once it is too old.
  func timeline(from now: Date) -> [(date: Date, content: WidgetContent)] {
    let end = writtenAt.addingTimeInterval(Self.validSeconds)
    guard content != .rest, now < end else { return [(now, .rest)] }
    return [(now, content), (end, .rest)]
  }
}

/// What the app is opened to do from outside of it, as Entry on Wear OS.
enum WidgetLink: String, CaseIterable {
  case walk, ride
  /// A recording of the kind last chosen, as by the Action button.
  case record
  case map

  private static let scheme = "organicmaps-watch"

  var url: URL { URL(string: "\(Self.scheme)://\(rawValue)")! }

  init?(_ url: URL) {
    guard url.scheme == Self.scheme, let link = url.host().flatMap(WidgetLink.init) else { return nil }
    self = link
  }

  /// Something begins at rest only: an outing and a countdown are just shown.
  func isStart(isOutingRunning: Bool, isCountingDown: Bool) -> Bool {
    self != .map && !isOutingRunning && !isCountingDown
  }
}

enum WidgetKind {
  static let map = "map"
  static let record = "record"
  static let card = "card"
}
