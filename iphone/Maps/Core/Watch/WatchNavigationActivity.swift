import ActivityKit

/// The Live Activity itself, as the rule below drives it.
protocol WatchNavigationActivity: AnyObject {
  var status: WatchNavigationActivityStatus { get }
  func start(_ tile: WatchNavigationTile, staleDate: Date) throws
  func update(_ tile: WatchNavigationTile, staleDate: Date, alert: WatchTurnAlert?)
  /// Also what an earlier run of the app left.
  func end()
}

enum WatchNavigationActivityStatus {
  case shown
  case dismissed
  /// By the system, after 8 hours.
  case ended
}

/// The tap on the wrist before a turn.
struct WatchTurnAlert: Equatable {
  let title: String
  let body: String
}

/// The next turn in the watch's Smart Stack while the iPhone navigates what was sent to the watch: an iPhone app cannot
/// open its watch app, and a touch on the tile does. It follows the send (WatchService) and decides nothing about it.
final class WatchNavigationActivityRule {
  struct Navigation {
    /// The send the iPhone navigates; nil without one.
    var sendId: Int64?
    var details: WatchNavigationDetails?
    var isBicycle = false
    /// A Live Activity is started only from the app in front.
    var isPhoneAppInFront = true
    var isPhoneAppBehind = false
    var isWatchAppInFront = false
  }

  /// Below 100 m the distance changes with every step. On foot 5 s are some 7 m, by bicycle 25 m: less than what the
  /// turn is told ahead. A new turn and an alert do not wait.
  static let updateInterval: TimeInterval = 5
  /// Standing, nothing changes: then it is only said that it lasts. Silent for longer than `staleAfter`, the iPhone is
  /// gone and its distance old. iOS 27.3 marks it stale two minutes after the last update at the earliest.
  static let renewInterval: TimeInterval = 30
  static let staleAfter: TimeInterval = 45

  private let activity: WatchNavigationActivity
  private let turnName: (WatchTurn, Int?) -> String
  private var shown: (tile: WatchNavigationTile, date: Date)?
  private var hiddenId: Int64?
  /// Dismissed by the user or refused by the system: not again in this navigation.
  private var isOver = false
  private var notice = WatchTurnNotice()

  init(activity: WatchNavigationActivity, turnName: @escaping (WatchTurn, Int?) -> String) {
    self.activity = activity
    self.turnName = turnName
    activity.end()
  }

  /// By the user on the watch, or the watch goes on by itself; the next send is shown again.
  func hide(_ sendId: Int64) {
    hiddenId = sendId
  }

  func end() {
    guard shown != nil else { return }
    shown = nil
    activity.end()
  }

  func update(_ navigation: Navigation, now: Date = Date()) {
    guard let sendId = navigation.sendId else {
      isOver = false
      notice = WatchTurnNotice()
      end()
      return
    }
    // Also unseen: a turn is told at its moment or not at all.
    let isTurnDue = navigation.details.map { notice.isDue($0, isBicycle: navigation.isBicycle) } ?? false
    guard sendId != hiddenId else {
      end()
      return
    }
    guard !isOver else { return }
    let tile = WatchNavigationTile(navigation.details, turnName: turnName, now: now)
    let staleDate = now.addingTimeInterval(Self.staleAfter)
    guard let shown, activity.status != .ended else {
      shown = nil
      start(tile, staleDate: staleDate, navigation: navigation, now: now)
      return
    }
    guard activity.status != .dismissed else {
      isOver = true
      self.shown = nil
      return
    }
    // With our app in front on the watch, or the iPhone in the hand, the turn is on the screen already.
    let isAlerting = isTurnDue && !tile.turnName.isEmpty && navigation.isPhoneAppBehind && !navigation.isWatchAppInFront
    let isNewTurn = tile.turn != shown.tile.turn || tile.roundaboutExit != shown.tile.roundaboutExit
    let interval = tile == shown.tile ? Self.renewInterval : Self.updateInterval
    guard isAlerting || isNewTurn || now.timeIntervalSince(shown.date) >= interval else { return }
    self.shown = (tile, now)
    activity.update(tile, staleDate: staleDate,
                    alert: isAlerting ? WatchTurnAlert(title: tile.turnName, body: tile.distance.text) : nil)
  }

  private func start(_ tile: WatchNavigationTile, staleDate: Date, navigation: Navigation, now: Date) {
    guard navigation.isPhoneAppInFront else { return }
    do {
      try activity.start(tile, staleDate: staleDate)
      shown = (tile, now)
    } catch {
      // Live Activities are off in the settings, or there are too many.
      isOver = true
      LOG(.info, "The navigation has no Live Activity: \(error)")
    }
  }
}

/// The moment of a turn's own notice, as the watch has it: once for each turn, 10 s before it at the route's pace,
/// within 30–50 m on foot and 40–250 m by bicycle. A mirror of `RouteFollower::GetNotice` (kTurnLeadSeconds,
/// kTurnLeadPedestrian and kTurnLeadBicycle of libs/wearable/route_follower.cpp), which the iPhone does not link.
struct WatchTurnNotice {
  private static let leadSeconds = 10.0
  private static let leadOnFoot = 30.0 ... 50.0
  private static let leadByBicycle = 40.0 ... 250.0
  /// On the way to one turn the distance only falls: grown by more than this, it is to the next one of the same kind.
  private static let nextTurnMeters = 10.0

  private var last: (turn: WatchTurn, exit: Int?, meters: Double)?
  private var isTold = false

  mutating func isDue(_ details: WatchNavigationDetails, isBicycle: Bool) -> Bool {
    guard details.turn != .none, details.turn != .destination,
          let meters = details.distanceToTurn?.meters, meters >= 0 else { return false }
    if last.map({ $0.turn != details.turn || $0.exit != details.roundaboutExit ||
        meters > $0.meters + Self.nextTurnMeters }) ?? true {
      isTold = false
    }
    last = (details.turn, details.roundaboutExit, meters)
    let range = isBicycle ? Self.leadByBicycle : Self.leadOnFoot
    let lead = min(max(Self.leadSeconds * details.metersPerSecond, range.lowerBound), range.upperBound)
    guard !isTold, meters <= lead else { return false }
    isTold = true
    return true
  }
}

private extension WatchNavigationDetails {
  /// The route's own pace on what is left.
  var metersPerSecond: Double {
    guard let remainingDistance, let remainingTimeSeconds, remainingTimeSeconds > 0 else { return 0 }
    return remainingDistance.meters / Double(remainingTimeSeconds)
  }
}

extension WatchNavigationTile {
  /// The iPhone tells no turn before the first position, off the route and while it plans it again: then what is left
  /// is the large number, by the finish's sign, as the watch's panel has it.
  init(_ details: WatchNavigationDetails?, turnName: (WatchTurn, Int?) -> String, now: Date) {
    let toTurn = details?.distanceToTurn.flatMap { $0.value >= 0 ? $0 : nil }
    let turn = toTurn == nil ? .destination : details?.turn ?? .none
    let left = details?.remainingDistance.map(Value.init)
    let distance = toTurn.map(Value.init) ?? left ?? Value(number: "–")
    self.init(turn: turn,
              roundaboutExit: details?.roundaboutExit,
              turnName: turnName(turn, details?.roundaboutExit),
              distance: distance,
              street: details?.nextStreet,
              left: left == distance ? nil : left,
              arrival: details?.remainingTimeSeconds.map { Self.arrival(now.addingTimeInterval(Double($0))) })
  }

  /// Without AM and PM, as on the watch.
  private static func arrival(_ date: Date) -> String {
    date.formatted(.dateTime.hour(.defaultDigits(amPM: .omitted)).minute())
  }
}

extension WatchNavigationTile.Value {
  init(_ distance: WatchDistance) {
    let unit: UnitLength = switch distance.unit {
    case .meters: .meters
    case .kilometers: .kilometers
    case .feet: .feet
    case .miles: .miles
    }
    let text = Measurement(value: distance.value, unit: unit)
      .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                              numberFormatStyle: .number.precision(.fractionLength(0 ... 1))))
    guard let space = text.lastIndex(where: \.isWhitespace) else {
      self.init(number: text)
      return
    }
    self.init(number: String(text[..<space]), unit: String(text[text.index(after: space)...]))
  }

  var text: String {
    unit.isEmpty ? number : "\(number)\u{A0}\(unit)"
  }
}

@available(iOS 18.0, *)
final class WatchNavigationLiveActivity: WatchNavigationActivity {
  private typealias Attributes = WatchNavigationLiveActivityAttributes

  private var activity: Activity<WatchNavigationLiveActivityAttributes>?

  var status: WatchNavigationActivityStatus {
    switch activity?.activityState {
    case .dismissed: .dismissed
    case .ended, nil: .ended
    default: .shown
    }
  }

  func start(_ tile: WatchNavigationTile, staleDate: Date) throws {
    end()
    activity = try LiveActivityManager.startActivity(Attributes(), content: content(tile, staleDate))
  }

  func update(_ tile: WatchNavigationTile, staleDate: Date, alert: WatchTurnAlert?) {
    guard let activity else { return }
    LiveActivityManager.update(activity, content: content(tile, staleDate), alert: alert.map {
      AlertConfiguration(title: "\($0.title)", body: "\($0.body)", sound: .default)
    })
  }

  func end() {
    Activity<Attributes>.activities.forEach(LiveActivityManager.stop)
    activity = nil
  }

  /// Above the track recording's where the system shows one of them.
  private func content(_ tile: WatchNavigationTile, _ staleDate: Date) -> ActivityContent<WatchNavigationTile> {
    ActivityContent(state: tile, staleDate: staleDate, relevanceScore: 100)
  }
}
