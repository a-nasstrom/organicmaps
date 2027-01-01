import Foundation

/// Messages between the iPhone app and the watch app over WatchConnectivity. Compiled into both apps.
///
/// Every message is a dictionary with `kind` and a binary property list `payload` of one of the types
/// below. Navigation field names follow `android/libs/wear-protocol`.
enum WatchProtocol {
  /// Bump only for incompatible changes: new optional fields need no bump.
  static let version = 1
  /// What a touch on the navigation's Live Activity opens: the iPhone its map, the watch the phone's route.
  static let navigationLink = URL(string: "om://navigation")!

  enum Key {
    static let version = "version"
    static let kind = "kind"
    static let payload = "payload"
    static let error = "error"
  }

  enum Kind: String {
    /// Phone -> watch, sent by the user from a list on the phone: `WatchBookmarks`. A message when the
    /// watch app is open, user info delivered when it opens otherwise; a file when it is big.
    case pushBookmarks = "bookmarks.push"
    /// Phone -> watch application context: `WatchRouteState`.
    case routeState = "route.state"
    /// Phone -> watch live message while navigating: `WatchNavigationDetails`.
    case navigationDetails = "navigation.details"
    /// Watch -> phone request; reply: `[WatchPhoneMap]`.
    case listMaps = "maps.list"
    /// Watch -> phone request with `[String]` map ids; the phone transfers the files.
    case sendMaps = "maps.send"
    /// Watch -> phone request; reply: `[WatchBookmarkCategory]`.
    case listBookmarkCategories = "bookmarks.list"
    /// Watch -> phone request with `[UInt64]`, one category id (property lists have no top-level numbers);
    /// reply: `WatchBookmarks`, or nothing when the list is
    /// too big for a reply and the phone transfers it as a file.
    case sendBookmarkCategory = "bookmarks.send"
    /// Watch -> phone request with `[Int64]`: the `navigationId` of the navigation to end, as by the phone's own
    /// Stop, and the watch's time of sending it in milliseconds since 1970 (`StopRequest`). Another navigation,
    /// started meanwhile, goes on; a stop older than `stopAcceptAge` is dropped. An empty reply.
    case stopNavigation = "navigation.stop"
    /// Watch -> phone with `[Int64]`: the `navigationId` the user hid on the watch, or that the watch goes on with by
    /// itself. The phone navigates on and takes its Live Activity away. A message, or user info delivered later when
    /// the phone is out of reach; an older phone ignores both.
    case hideNavigation = "navigation.hide"
    /// Phone -> watch user info with `[String]`, map ids whose file transfer failed on the phone's side: the watch
    /// tells the map did not come. Only the sending side learns of a failed transfer.
    case mapTransferFailed = "maps.failed"
    /// Phone -> watch live message with no payload while the phone navigates what it sent: it is here, also without a
    /// position, every `aliveInterval`. An older watch ignores it.
    case alive = "navigation.alive"
  }

  /// What the phone's side of the link knows, in `WatchRouteState.phoneLink` while it sent something; nil (1) from an
  /// older iPhone. 2: it sends `alive` every `aliveInterval`, so the watch may judge it by silence. As
  /// `WearNavigationData.KEY_PHONE_LINK` on Wear OS.
  static let phoneLinkVersion = 2

  /// While the phone navigates what it sent, its `alive` comes this often.
  static let aliveInterval: TimeInterval = 2
  /// With nothing from a phone that sends `alive` for this long while it navigates what it sent, the watch counts it
  /// as lost and offers to go on by itself; an older iPhone is never judged so. As `WearNavigationData.PHONE_LOST_MS`
  /// on Wear OS.
  static let phoneLostAfter: TimeInterval = 20

  /// A stop that reaches the phone later than `stopAcceptAge` after the watch sent it is dropped; the watch waits
  /// `stopWait` for the reply, then tells it could not reach the phone. The phone's limit is the shorter, so that a
  /// stop it still does is answered before the watch gives up. As `WearNavigationData.STOP_ACCEPT_MS` and
  /// `STOP_WAIT_MS` on Wear OS.
  static let stopAcceptAge: TimeInterval = 8
  static let stopWait: TimeInterval = 10

  /// A route the user sent (`navigationId`, the time of the send) is asked about only within this time of the send as
  /// the watch reads it: later, a question would come out of context, and the route stays in the menu, shown on the
  /// map when the watch is free. As `WearNavigationData.SEND_ASKED_MS` on Wear OS.
  static let sendAskedAge: TimeInterval = 120

  /// Whether the user's send is recent enough to ask about; a watch clock behind the iPhone's counts as recent.
  static func isRecentSend(_ navigationId: Int64?, now: Date) -> Bool {
    guard let navigationId, navigationId != 0 else { return false }
    return now.timeIntervalSince1970 * 1000 - Double(navigationId) <= sendAskedAge * 1000
  }

  /// The application context outlives the iPhone's app: killed or replaced, it clears nothing until it starts again. So
  /// while what the user sent lasts, the iPhone writes the time in its state (`WatchRouteState.seenAt`) with every
  /// change and at least every `sendRenewInterval`, and the watch takes a route by how long its iPhone has been silent
  /// (`sentRoute`): the iPhone's state now up to `sendCurrentAge`, then the menu's row only (the iPhone may have died
  /// on the way), nothing after `sendKeptAge`. An older iPhone writes no time: the send's own counts. As
  /// `WearNavigationData.SEND_RENEW_MS`, `SEND_CURRENT_MS` and `SEND_KEPT_MS` on Wear OS.
  static let sendRenewInterval: TimeInterval = 10 * 60
  static let sendCurrentAge: TimeInterval = 60 * 60
  static let sendKeptAge: TimeInterval = 12 * 60 * 60

  /// What a sent route is to the watch.
  enum SentRoute {
    case current, menuOnly, gone
  }

  /// By the iPhone's last word in milliseconds; a watch clock behind the iPhone's counts as current.
  static func sentRoute(seenAt: Int64, now: Date) -> SentRoute {
    let silence = now.timeIntervalSince1970 - Double(seenAt) / 1000
    if silence <= sendCurrentAge {
      return .current
    }
    return silence <= sendKeptAge ? .menuOnly : .gone
  }

  /// A stop of the navigation the watch names, with the watch's time of sending it. The payload is `[id, time]`: an
  /// older iPhone reads only its first number, and an older watch sends `[id]`, which is taken as in time.
  struct StopRequest: Equatable {
    var navigationId: Int64
    var sentAtMilliseconds: Int64?

    init(navigationId: Int64, sentAt: Date) {
      self.navigationId = navigationId
      sentAtMilliseconds = Int64(sentAt.timeIntervalSince1970 * 1000)
    }

    /// From one number or more (a later watch may add more); nil for an empty payload.
    init?(payload: [Int64]) {
      guard let id = payload.first else { return nil }
      navigationId = id
      sentAtMilliseconds = payload.count > 1 ? payload[1] : nil
    }

    var payload: [Int64] { [navigationId] + (sentAtMilliseconds.map { [$0] } ?? []) }

    /// Still in time: later, the watch has told the user it could not reach the phone. Untimed, it is.
    func isInTime(now: Date) -> Bool {
      guard let sentAtMilliseconds else { return true }
      return Double(Int64(now.timeIntervalSince1970 * 1000) - sentAtMilliseconds) <= WatchProtocol.stopAcceptAge * 1000
    }
  }

  /// Metadata of transferred files.
  enum FileKind: String {
    case map
    case bookmarks
  }

  enum FileKey {
    static let kind = "kind"
    static let name = "name"
  }

  static func message(_ kind: Kind, _ payload: some Encodable) throws -> [String: Any] {
    try [Key.version: version, Key.kind: kind.rawValue, Key.payload: encode(payload)]
  }

  static func encode(_ value: some Encodable) throws -> Data {
    let encoder = PropertyListEncoder()
    encoder.outputFormat = .binary
    return try encoder.encode(value)
  }

  static func decode<T: Decodable>(_ type: T.Type, from data: Data) throws -> T {
    try PropertyListDecoder().decode(type, from: data)
  }

  static func kind(of message: [String: Any]) -> Kind? {
    guard message[Key.version] as? Int == version, let kind = message[Key.kind] as? String else { return nil }
    return Kind(rawValue: kind)
  }

  static func payload<T: Decodable>(_ type: T.Type, of message: [String: Any]) -> T? {
    guard let data = message[Key.payload] as? Data else { return nil }
    return try? decode(type, from: data)
  }
}

/// Points as interleaved latitude and longitude, 32-bit floats: about 1 m precision, half the size.
struct WatchPolyline: Codable, Equatable {
  var coordinates: Data

  init(latLons: [(Double, Double)]) {
    var floats = [Float32]()
    floats.reserveCapacity(latLons.count * 2)
    for (lat, lon) in latLons {
      floats.append(Float32(lat))
      floats.append(Float32(lon))
    }
    coordinates = floats.withUnsafeBufferPointer { Data(buffer: $0) }
  }

  init(coordinates: Data) {
    self.coordinates = coordinates
  }

  var latLons: [(Double, Double)] {
    coordinates.withUnsafeBytes { raw in
      let floats = raw.bindMemory(to: Float32.self)
      return stride(from: 0, to: floats.count - 1, by: 2).map { (Double(floats[$0]), Double(floats[$0 + 1])) }
    }
  }

  /// The line's length on the ground, as WearRoute.meters on Wear OS.
  var meters: Double {
    let points = latLons
    guard points.count > 1 else { return 0 }
    return zip(points, points.dropFirst()).reduce(0) { $0 + Self.greatCircleMeters($1.0, $1.1) }
  }

  private static func greatCircleMeters(_ from: (Double, Double), _ to: (Double, Double)) -> Double {
    let radians = Double.pi / 180
    let phi1 = from.0 * radians
    let phi2 = to.0 * radians
    let dPhi = phi2 - phi1
    let dLambda = (to.1 - from.1) * radians
    let h = sin(dPhi / 2) * sin(dPhi / 2) + cos(phi1) * cos(phi2) * sin(dLambda / 2) * sin(dLambda / 2)
    return 2 * 6_371_008.8 * asin(min(1, h.squareRoot()))
  }
}

/// A distance with its unit, as the phone shows it.
struct WatchDistance: Codable, Equatable {
  enum Unit: Int, Codable {
    case meters, kilometers, feet, miles
  }

  var value: Double
  var unit: Unit

  /// In meters, whatever the unit the phone sent.
  var meters: Double {
    switch unit {
    case .meters: value
    case .kilometers: value * 1000
    case .feet: value * 0.3048
    case .miles: value * 1609.344
    }
  }
}

/// The same values as `RouteTurnDirection` in the iPhone app.
enum WatchTurn: Int, Codable {
  case none, straight, right, sharpRight, slightRight, left, sharpLeft, slightLeft, uTurnLeft, uTurnRight,
       enterRoundabout, leaveRoundabout, stayOnRoundabout, startAtEndOfStreet, destination, exitHighwayLeft,
       exitHighwayRight
}

/// The iPhone's routers, by MWMRouterType's numbers.
enum WatchRouterType: Int, Codable {
  case vehicle, pedestrian, publicTransport, bicycle, ruler

  /// As the core's routing::RouterType, the number wearable::phone_route reads on the watch.
  var coreRouter: Int {
    switch self {
    case .vehicle: 0
    case .pedestrian: 1
    case .bicycle: 2
    case .publicTransport: 3
    case .ruler: 4
    }
  }

  /// Whether the iPhone sends a route of this router to the watch: a one-line mirror of the watch core's
  /// wearable::phone_route::GetWatchVehicle (on foot and by bicycle only), as the iPhone does not link that library;
  /// `WatchRouterTypeTests` pins it to the core's numbers.
  var isForWatch: Bool {
    self == .pedestrian || self == .bicycle
  }
}

/// The phone's route: sent when it is built, changed or closed. The latest state wins.
struct WatchRouteState: Codable, Equatable {
  /// nil when there is no route.
  var polyline: WatchPolyline?
  var routerType: WatchRouterType?
  /// The name of where the route goes, as the iPhone shows it; nil for a point without one or from an older iPhone.
  var destination: String?
  /// The phone follows the route (navigation is started).
  var isNavigating = false
  /// The phone's navigation: its start in milliseconds since 1970, kept through reroutes until the route closes. A
  /// phone that sends it ends the navigation on `stopNavigation`; an older one sends none.
  var navigationId: Int64?
  /// Sent by the iPhone's switch "Show on watch" at the start of a navigation, not by the user's tap: the watch asks
  /// nothing and taps nothing. nil from an older iPhone; an older watch asks as of any send.
  var isAutomatic: Bool?
  /// `WatchProtocol.phoneLinkVersion` from an iPhone that says it is here every 2 s; nil from an older one.
  var phoneLink: Int?
  /// When the iPhone last said that what it sent lasts, in milliseconds since 1970; nil from an older one.
  var seenAt: Int64?
  var details: WatchNavigationDetails?
}

extension WatchRouteState {
  /// Where the route goes and how long it is, for the question as it comes (full run P3): its length alone when the
  /// iPhone names no place (an older iPhone); nil without a route. As phoneRouteSummary on Wear OS.
  func summary(distance: (Double) -> String) -> String? {
    guard let polyline else { return nil }
    let length = distance(polyline.meters)
    guard let destination, !destination.isEmpty else { return length }
    return "\(destination) • \(length)"
  }
}

/// Ephemeral navigation details sent while navigating.
struct WatchNavigationDetails: Codable, Equatable {
  var turn: WatchTurn = .none
  var roundaboutExit: Int?
  var distanceToTurn: WatchDistance?
  var nextStreet: String?
  var remainingDistance: WatchDistance?
  var remainingTimeSeconds: Int?
  /// The turn after the next one when it follows soon.
  var thenTurn: WatchTurn?
  /// Of the route passed, from 0 to 1.
  var completion: Double?
  /// Off the route: how far it is.
  var distanceToRoute: WatchDistance?
  /// The climbing left, in meters.
  var remainingAscent: Int?
  /// On the approach to the route's start: what is left is to the start.
  var toStart: Bool?
}

/// A map downloaded on the phone.
struct WatchPhoneMap: Codable, Identifiable, Hashable {
  /// The file name without extension, also the country id.
  var id: String
  var name: String
  var sizeBytes: Int64
  /// Data version of the file, like 261110.
  var version: Int64
}

struct WatchBookmarkCategory: Codable, Identifiable, Hashable {
  var id: UInt64
  var name: String
  var bookmarksCount: Int
  var tracksCount: Int
}

/// The bookmarks and tracks of one category, transferred as a file.
struct WatchBookmarks: Codable {
  struct Bookmark: Codable {
    var name: String
    var latitude: Double
    var longitude: Double
    var color: UInt32 // ARGB
  }

  struct Track: Codable {
    var name: String
    var color: UInt32 // ARGB
    /// A track may have gaps: each part is drawn as a separate line.
    var parts: [WatchPolyline]
  }

  var categoryId: UInt64
  var name: String
  var bookmarks: [Bookmark]
  var tracks: [Track]
}
