@testable import Organic_Maps__Debug_
import XCTest

private final class ActivityMock: WatchNavigationActivity {
  enum Call: Equatable {
    case start, update, end
    case alert(String, String)
  }

  var status = WatchNavigationActivityStatus.shown
  var isRefused = false
  private(set) var calls = [Call]()
  private(set) var tile: WatchNavigationTile?
  private(set) var staleDate: Date?

  func start(_ tile: WatchNavigationTile, staleDate: Date) throws {
    if isRefused {
      throw CocoaError(.featureUnsupported)
    }
    status = .shown
    (self.tile, self.staleDate) = (tile, staleDate)
    calls.append(.start)
  }

  func update(_ tile: WatchNavigationTile, staleDate: Date, alert: WatchTurnAlert?) {
    (self.tile, self.staleDate) = (tile, staleDate)
    calls.append(alert.map { .alert($0.title, $0.body) } ?? .update)
  }

  func end() {
    calls.append(.end)
  }

  func takeCalls() -> [Call] {
    defer { calls = [] }
    return calls
  }
}

private func meters(_ value: Double) -> WatchDistance {
  WatchDistance(value: value, unit: .meters)
}

/// 1 m/s on what is left unless told.
private func details(_ toTurn: Double, _ turn: WatchTurn = .left, exit: Int? = nil, left: Double = 2000,
                     seconds: Int = 2000) -> WatchNavigationDetails {
  WatchNavigationDetails(turn: turn, roundaboutExit: exit, distanceToTurn: meters(toTurn),
                         remainingDistance: meters(left), remainingTimeSeconds: seconds)
}

/// When the navigation sent to the watch has its Live Activity, and what goes out to it.
final class WatchNavigationActivityTests: XCTestCase {
  private let activity = ActivityMock()
  private lazy var rule = WatchNavigationActivityRule(activity: activity) { turn, _ in turn == .none ? "" : "\(turn)" }
  private var navigation = WatchNavigationActivityRule.Navigation(sendId: 1, details: details(200))
  private var now = Date(timeIntervalSince1970: 1_798_800_000)

  override func setUp() {
    super.setUp()
    _ = rule
    // What a killed run left is ended first.
    XCTAssertEqual(activity.takeCalls(), [.end])
  }

  private func update(after seconds: TimeInterval = 1,
                      _ change: (inout WatchNavigationActivityRule.Navigation) -> Void = { _ in }) -> [ActivityMock.Call] {
    change(&navigation)
    now += seconds
    rule.update(navigation, now: now)
    return activity.takeCalls()
  }

  private func goBehind() {
    navigation.isPhoneAppInFront = false
    navigation.isPhoneAppBehind = true
  }

  func test_ItLastsAsLongAsTheSentNavigation() {
    // Planned, by car or not sent.
    XCTAssertEqual(update { $0.sendId = nil }, [])
    XCTAssertEqual(update { $0.sendId = 1 }, [.start])
    XCTAssertEqual(update { $0.sendId = nil }, [.end])
    XCTAssertEqual(update(), [])
    XCTAssertEqual(update { $0.sendId = 2 }, [.start])
  }

  func test_ItStartsOnlyWithTheAppInFront() {
    XCTAssertEqual(update { $0.isPhoneAppInFront = false }, [])
    XCTAssertEqual(update { $0.isPhoneAppInFront = true }, [.start])
  }

  func test_OnlyAShownChangeGoesOutAndNotTooOften() {
    XCTAssertEqual(update(), [.start])
    XCTAssertEqual(update { $0.details = details(198) }, [])
    XCTAssertEqual(update(after: 4) { $0.details = details(194) }, [.update])
    XCTAssertEqual(activity.tile?.distance.number, "194")
    // Of another turn at once.
    XCTAssertEqual(update { $0.details = details(300, .right) }, [.update])
    XCTAssertEqual(update { $0.details = details(300, .enterRoundabout, exit: 2) }, [.update])
    XCTAssertEqual(update { $0.details = details(300, .enterRoundabout, exit: 3) }, [.update])
    // The same texts: not at all, until it is time to say that they last.
    let after = WatchNavigationActivityRule.renewInterval
    XCTAssertEqual(update(after: after - 1) { $0.details?.remainingTimeSeconds = 2001 }, [])
  }

  func test_StandingItIsSaidToLast() {
    XCTAssertEqual(update(), [.start])
    XCTAssertEqual(activity.staleDate, now + WatchNavigationActivityRule.staleAfter)
    // The arrival of one who stands moves on with the clock: kept here.
    let arrival = now + 2000
    var calls = [ActivityMock.Call]()
    for _ in 0 ..< 29 {
      calls += update { $0.details?.remainingTimeSeconds = Int(arrival.timeIntervalSince(now)) - 1 }
    }
    XCTAssertEqual(calls, [])
    XCTAssertEqual(update { $0.details?.remainingTimeSeconds = Int(arrival.timeIntervalSince(now)) - 1 }, [.update])
    XCTAssertEqual(activity.staleDate, now + WatchNavigationActivityRule.staleAfter)
    XCTAssertGreaterThan(WatchNavigationActivityRule.staleAfter, WatchNavigationActivityRule.renewInterval)
  }

  func test_HiddenOnTheWatchItGoesUntilTheNextSend() {
    XCTAssertEqual(update(), [.start])
    // Another send's, told late.
    rule.hide(7)
    XCTAssertEqual(update(), [])
    rule.hide(1)
    XCTAssertEqual(update(), [.end])
    XCTAssertEqual(update(after: 60), [])
    XCTAssertEqual(update { $0.sendId = 2 }, [.start])
  }

  func test_DismissedOrRefusedItIsNotBackInThisNavigation() {
    XCTAssertEqual(update(), [.start])
    activity.status = .dismissed
    XCTAssertEqual(update(after: 10) { $0.details = details(100) }, [])
    XCTAssertEqual(update(after: 10) { $0.sendId = 2 }, [])
    XCTAssertEqual(update { $0.sendId = nil }, [])
    activity.isRefused = true
    XCTAssertEqual(update { $0.sendId = 3 }, [])
    activity.isRefused = false
    XCTAssertEqual(update(), [])
    XCTAssertEqual(update { $0.sendId = nil }, [])
    XCTAssertEqual(update { $0.sendId = 4 }, [.start])
  }

  func test_EndedByTheSystemItIsBackWithTheApp() {
    XCTAssertEqual(update(), [.start])
    goBehind()
    activity.status = .ended
    XCTAssertEqual(update(after: 10), [])
    XCTAssertEqual(update { $0.isPhoneAppInFront = true }, [.start])
  }

  func test_ATurnTapsOnceAtItsMoment() {
    XCTAssertEqual(update(), [.start])
    goBehind()
    XCTAssertEqual(update(after: 10) { $0.details = details(31) }, [.update])
    XCTAssertEqual(update { $0.details = details(30) }, [.alert("left", WatchNavigationTile.Value(meters(30)).text)])
    XCTAssertEqual(update(after: 10) { $0.details = details(12) }, [.update])
    // The next one, to the same side and close.
    XCTAssertEqual(update(after: 10) { $0.details = details(28) }, [.alert("left", WatchNavigationTile.Value(meters(28)).text)])
  }

  func test_ATurnSeenOnAScreenDoesNotTap() {
    XCTAssertEqual(update(), [.start])
    XCTAssertEqual(update(after: 10) { $0.details = details(25) }, [.update])
    // Its moment has passed.
    goBehind()
    XCTAssertEqual(update(after: 10) { $0.details = details(15) }, [.update])
    XCTAssertEqual(update(after: 10) {
      $0.details = details(25, .right)
      $0.isWatchAppInFront = true
    }, [.update])
  }
}

/// The turn's moment, as RouteFollower_TurnNotices has it on the watch.
final class WatchTurnNoticeTests: XCTestCase {
  private func lead(metersPerSecond: Double, isBicycle: Bool) -> Double? {
    var notice = WatchTurnNotice()
    return stride(from: 400.0, through: 0, by: -1).first {
      notice.isDue(details($0, left: 1000 * metersPerSecond, seconds: 1000), isBicycle: isBicycle)
    }
  }

  func test_TenSecondsAheadWithinTheLimits() {
    XCTAssertEqual(lead(metersPerSecond: 1, isBicycle: false), 30)
    XCTAssertEqual(lead(metersPerSecond: 4, isBicycle: false), 40)
    XCTAssertEqual(lead(metersPerSecond: 9, isBicycle: false), 50)
    XCTAssertEqual(lead(metersPerSecond: 3, isBicycle: true), 40)
    XCTAssertEqual(lead(metersPerSecond: 6, isBicycle: true), 60)
    XCTAssertEqual(lead(metersPerSecond: 30, isBicycle: true), 250)
  }

  func test_TheFinishAndNoTurnAreNotTold() {
    var notice = WatchTurnNotice()
    XCTAssertFalse(notice.isDue(details(10, .destination), isBicycle: false))
    XCTAssertFalse(notice.isDue(details(-1, .none), isBicycle: false))
  }
}

/// The texts of the tile.
final class WatchNavigationTileTests: XCTestCase {
  private let now = Date(timeIntervalSince1970: 1_798_800_000)

  private func tile(_ details: WatchNavigationDetails?) -> WatchNavigationTile {
    WatchNavigationTile(details, turnName: { turn, _ in "\(turn)" }, now: now)
  }

  func test_TheUnitIsApart() {
    let value = WatchNavigationTile.Value(WatchDistance(value: 12.5, unit: .kilometers))
    XCTAssertEqual(value.number, 12.5.formatted())
    XCTAssertFalse(value.unit.isEmpty)
    XCTAssertEqual(WatchNavigationTile.Value(meters(120)).number, "120")
  }

  func test_ATurn() {
    let shown = tile(WatchNavigationDetails(turn: .enterRoundabout, roundaboutExit: 3, distanceToTurn: meters(120),
                                            nextStreet: "Ring", remainingDistance: WatchDistance(value: 2, unit: .miles),
                                            remainingTimeSeconds: 600))
    XCTAssertEqual(shown.turn, .enterRoundabout)
    XCTAssertEqual(shown.roundaboutExit, 3)
    XCTAssertEqual(shown.distance, .init(meters(120)))
    XCTAssertEqual(shown.left, .init(WatchDistance(value: 2, unit: .miles)))
    XCTAssertEqual(shown.street, "Ring")
    XCTAssertEqual(shown.arrival?.contains("M"), false)
  }

  /// Before the first position, off the route and while it is planned again the iPhone tells no turn (−1 m).
  func test_WithoutATurnWhatIsLeftIsTheLargeNumber() {
    let shown = tile(details(-1, .none, left: 850))
    XCTAssertEqual(shown.turn, .destination)
    XCTAssertEqual(shown.distance, .init(meters(850)))
    XCTAssertNil(shown.left)
    XCTAssertNotNil(shown.arrival)
    XCTAssertEqual(tile(nil).distance, .init(number: "–"))
  }

  func test_TheDistanceToTheFinishIsToldOnce() {
    XCTAssertNil(tile(details(90, .destination, left: 90)).left)
    // A stop on the way.
    XCTAssertEqual(tile(details(90, .destination, left: 400)).left, .init(meters(400)))
  }

  func test_TheTurnsHaveWords() {
    XCTAssertFalse(WatchDataSource.text(turn: WatchTurn.left.rawValue, roundaboutExit: 0).isEmpty)
    XCTAssertNotEqual(WatchDataSource.text(turn: WatchTurn.left.rawValue, roundaboutExit: 0),
                      WatchDataSource.text(turn: WatchTurn.right.rawValue, roundaboutExit: 0))
    XCTAssertTrue(WatchDataSource.text(turn: WatchTurn.none.rawValue, roundaboutExit: 0).isEmpty)
  }
}
