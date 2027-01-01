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

/// The switch "Show on watch" sends the start of a navigation, as WearBridge on Android.
final class WatchNavigationSwitchTests: XCTestCase {
  func test_TheStartIsSentOnce() {
    var sender = WatchNavigationSwitch()
    // Planning sends nothing.
    XCTAssertFalse(sender.sends(isOn: true, isNavigating: false, hasRoute: true))
    XCTAssertTrue(sender.sends(isOn: true, isNavigating: true, hasRoute: true))
    // The positions after it, a reroute, a lost route too: no start.
    XCTAssertFalse(sender.sends(isOn: true, isNavigating: true, hasRoute: true))
    XCTAssertFalse(sender.sends(isOn: true, isNavigating: true, hasRoute: false))
    XCTAssertFalse(sender.sends(isOn: true, isNavigating: true, hasRoute: true))
    // The next navigation is another send.
    XCTAssertFalse(sender.sends(isOn: true, isNavigating: false, hasRoute: true))
    XCTAssertTrue(sender.sends(isOn: true, isNavigating: true, hasRoute: true))
  }

  func test_TurnedOnDuringANavigationItSendsIt() {
    var sender = WatchNavigationSwitch()
    XCTAssertFalse(sender.sends(isOn: false, isNavigating: true, hasRoute: true))
    XCTAssertTrue(sender.sends(isOn: true, isNavigating: true, hasRoute: true))
    // Off and on again: the same navigation, maybe hidden on the watch.
    XCTAssertFalse(sender.sends(isOn: false, isNavigating: true, hasRoute: true))
    XCTAssertFalse(sender.sends(isOn: true, isNavigating: true, hasRoute: true))
  }

  /// By car, or a followed track whose route is not built yet.
  func test_ItWaitsForARouteTheWatchTakes() {
    var sender = WatchNavigationSwitch()
    XCTAssertFalse(sender.sends(isOn: true, isNavigating: true, hasRoute: false))
    XCTAssertTrue(sender.sends(isOn: true, isNavigating: true, hasRoute: true))
  }

  func test_TheStateSaysWhoSentIt() throws {
    var sent = WatchRouteState()
    sent.isAutomatic = true
    XCTAssertEqual(try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(sent)).isAutomatic, true)
    // By the user, or an older iPhone: no key.
    sent.isAutomatic = nil
    XCTAssertNil(try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(sent)).isAutomatic)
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

/// The route's question on the watch names where it goes and how long it is (full run P3).
final class WatchRouteSummaryTests: XCTestCase {
  func test_TheRouteSaysWhereItGoes() throws {
    var sent = WatchRouteState()
    sent.polyline = WatchPolyline(latLons: [(46.6, 14.3), (46.61, 14.3), (46.62, 14.3)])
    sent.destination = "Klagenfurter Hütte"
    let decoded = try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(sent))
    XCTAssertEqual(decoded.destination, "Klagenfurter Hütte")
    // A hundredth of a degree of latitude, twice: some 2.2 km, as WearRoute.meters.
    XCTAssertEqual(try XCTUnwrap(decoded.polyline).meters, 2224, accuracy: 5)
    XCTAssertEqual(decoded.summary { _ in "2.2 km" }, "Klagenfurter Hütte • 2.2 km")
    // An older iPhone names none: the length alone.
    sent.destination = nil
    let older = try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(sent))
    XCTAssertNil(older.destination)
    XCTAssertEqual(older.summary { _ in "2.2 km" }, "2.2 km")
    XCTAssertNil(WatchRouteState().summary { _ in "0 m" })
  }
}

/// A route the user sent is asked about only while the send is recent, as on Wear OS (full run P2).
final class WatchSendAskedTests: XCTestCase {
  func test_ASendIsAskedAboutOnlyWhileItIsRecent() {
    let sent: Int64 = 1_766_400_000_000
    let at = { (milliseconds: Int64) in Date(timeIntervalSince1970: Double(sent + milliseconds) / 1000) }
    XCTAssertTrue(WatchProtocol.isRecentSend(sent, now: at(5000)))
    XCTAssertTrue(WatchProtocol.isRecentSend(sent, now: at(Int64(WatchProtocol.sendAskedAge * 1000))))
    // Read as the app opens minutes later: no question.
    XCTAssertFalse(WatchProtocol.isRecentSend(sent, now: at(Int64(WatchProtocol.sendAskedAge * 1000) + 1)))
    // A watch clock behind the iPhone's.
    XCTAssertTrue(WatchProtocol.isRecentSend(sent, now: at(-30000)))
    // Nothing sent, or an older iPhone.
    XCTAssertFalse(WatchProtocol.isRecentSend(nil, now: at(0)))
  }
}

/// A sent route is the iPhone's state only while the iPhone says so, as on Wear OS (Wear OS run 2, P2-6).
final class WatchSentRouteAgeTests: XCTestCase {
  func test_ASentRouteIsTheIPhonesStateOnlyWhileTheIPhoneSaysSo() {
    let seen: Int64 = 1_766_400_000_000
    let after = { (seconds: TimeInterval) in
      WatchProtocol.sentRoute(seenAt: seen, now: Date(timeIntervalSince1970: Double(seen) / 1000 + seconds))
    }
    XCTAssertEqual(after(0), .current)
    XCTAssertEqual(after(WatchProtocol.sendCurrentAge - 1), .current)
    // Silent for more than an hour: not shown by itself, still in the menu.
    XCTAssertEqual(after(WatchProtocol.sendCurrentAge + 1), .menuOnly)
    XCTAssertEqual(after(WatchProtocol.sendKeptAge + 1), .gone)
    // A watch clock behind the iPhone's.
    XCTAssertEqual(after(-30), .current)
  }

  func test_TheIPhoneSaysWhenItsSendLasted() throws {
    var sent = WatchRouteState()
    sent.navigationId = 7
    sent.seenAt = 9000
    XCTAssertEqual(try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(sent)).seenAt, 9000)
    // An older iPhone writes no time.
    sent.seenAt = nil
    XCTAssertNil(try WatchProtocol.decode(WatchRouteState.self, from: WatchProtocol.encode(sent)).seenAt)
  }
}
