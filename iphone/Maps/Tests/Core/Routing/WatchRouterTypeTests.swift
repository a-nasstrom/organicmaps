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
