@testable import Organic_Maps__Debug_
import XCTest

/// The iPhone's mirror of the watch core's rule of what the watch takes (wearable::phone_route::GetWatchVehicle): the
/// same routing::RouterType numbers, on foot (1) and by bicycle (2) only.
final class WatchRouterTypeTests: XCTestCase {
  func test_OnlyRoutesOnFootAndByBicycleAreForTheWatch() {
    let all: [WatchRouterType] = [.vehicle, .pedestrian, .publicTransport, .bicycle, .ruler]
    XCTAssertEqual(all.map(\.coreRouter), [0, 1, 3, 2, 4])
    XCTAssertEqual(all.filter(\.isForWatch).map(\.coreRouter), [1, 2])
    // The numbers the protocol carries are MWMRouterType's.
    XCTAssertEqual(WatchRouterType.publicTransport.rawValue, Int(MWMRouterType.publicTransport.rawValue))
    XCTAssertEqual(WatchRouterType.bicycle.rawValue, Int(MWMRouterType.bicycle.rawValue))
  }
}

/// The watch's "Stop on iPhone": a stop not delivered within `WatchProtocol.stopAcceptAge` is dropped by the iPhone,
/// before the watch gives up at `stopWait`, as on Wear OS (`WearNavigationData.STOP_ACCEPT_MS`, `STOP_WAIT_MS`).
final class WatchStopRequestTests: XCTestCase {
  func test_AStopNamesItsNavigationAndItsTime() {
    let sentAt = Date(timeIntervalSince1970: 1_734_700_600)
    let stop = WatchProtocol.StopRequest(navigationId: 1_734_700_000_000, sentAt: sentAt)
    XCTAssertEqual(WatchProtocol.StopRequest(payload: stop.payload), stop)
    XCTAssertNil(WatchProtocol.StopRequest(payload: []))
  }

  func test_AStopTalksToIPhonesAndWatchesOfEveryVersion() {
    let sentAt = Date(timeIntervalSince1970: 1_734_700_600)
    let stop = WatchProtocol.StopRequest(navigationId: 1_734_700_000_000, sentAt: sentAt)
    // An older iPhone reads only the first number of a new watch's stop.
    XCTAssertEqual(stop.payload.first, 1_734_700_000_000)
    // An older watch's stop names only its navigation: in time, however late.
    let older = WatchProtocol.StopRequest(payload: [1_734_700_000_000])
    XCTAssertEqual(older?.navigationId, 1_734_700_000_000)
    XCTAssertNil(older?.sentAtMilliseconds)
    XCTAssertEqual(older?.isInTime(now: sentAt.addingTimeInterval(3600)), true)
    // A later watch may add numbers.
    XCTAssertEqual(WatchProtocol.StopRequest(payload: stop.payload + [7]), stop)
  }

  func test_AStopThatComesTooLateIsDropped() {
    let sentAt = Date(timeIntervalSince1970: 1_734_700_600)
    let stop = WatchProtocol.StopRequest(navigationId: 1, sentAt: sentAt)
    XCTAssertTrue(stop.isInTime(now: sentAt.addingTimeInterval(WatchProtocol.stopAcceptAge)))
    XCTAssertFalse(stop.isInTime(now: sentAt.addingTimeInterval(WatchProtocol.stopAcceptAge + 1)))
    // Dropped before the watch gives up: the watch never says it failed for a stop the iPhone did.
    XCTAssertLessThan(WatchProtocol.stopAcceptAge, WatchProtocol.stopWait)
    // The watch's clock a little ahead of the iPhone's.
    XCTAssertTrue(stop.isInTime(now: sentAt.addingTimeInterval(-3)))
  }
}

/// The iPhone tells the watch it says "alive" every 2 s; an older iPhone's state has no such word, and the watch
/// does not judge it by silence.
final class WatchPhoneLinkTests: XCTestCase {
  func test_OnlyAnIPhoneThatSaysAliveIsJudgedBySilence() throws {
    var sent = WatchRouteState()
    sent.navigationId = 1_734_700_000_000
    sent.phoneLink = WatchProtocol.phoneLinkVersion
    let decoded = try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(sent))
    XCTAssertEqual(decoded.phoneLink, 2)
    // An older iPhone's state: the same keys without phoneLink.
    var older = sent
    older.phoneLink = nil
    let olderDecoded = try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(older))
    XCTAssertNil(olderDecoded.phoneLink)
    XCTAssertLessThan(WatchProtocol.aliveInterval * 5, WatchProtocol.phoneLostAfter)
  }
}
