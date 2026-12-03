import CoreLocation
import os

/// Routes built on the watch and guidance along them, without the phone. Building and guidance run on
/// a serial queue; the router reads the maps the map model registers.
@MainActor
final class Navigator: ObservableObject {
  enum Phase: Equatable {
    case idle
    case building
    /// The route is shown before the user starts.
    case preview
    case navigating
  }

  struct Destination: Equatable {
    var name: String
    var coordinate: CLLocationCoordinate2D
    var type: WatchRouteType

    static func == (lhs: Destination, rhs: Destination) -> Bool {
      lhs.name == rhs.name && lhs.type == rhs.type && lhs.coordinate.latitude == rhs.coordinate.latitude &&
        lhs.coordinate.longitude == rhs.coordinate.longitude
    }
  }

  private enum Constants {
    /// Positions in a row off the route before it is rebuilt, and the pause between rebuilds.
    static let offRouteLimit = 3
    static let rebuildInterval: TimeInterval = 10
    /// Trails nearby are searched this far.
    static let trailsRadius = 5000.0
  }

  @Published private(set) var phase = Phase.idle
  @Published private(set) var destination: Destination?
  @Published private(set) var route: WatchPolyline?
  @Published private(set) var distanceMeters = 0.0
  @Published private(set) var timeSeconds = 0.0
  @Published private(set) var details: WatchNavigationDetails?
  /// The localization key of the last failure.
  @Published var errorKey: String?

  private let queue = DispatchQueue(label: "app.organicmaps.watch.route", qos: .userInitiated)
  private var router: WatchRouter?
  private var isFollowingTrack = false
  private var lastRebuild = Date.distantPast
  private var isUpdating = false
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "route")

  /// Called when the map loads and when its maps change.
  func mapsDidChange(_ map: WatchMapCore) {
    let router = router ?? WatchRouter(map: map.map)
    self.router = router
    let countries = map.countryIds
    queue.async { router.setCountries(countries) }
  }

  func build(to destination: Destination, from location: CLLocation?) {
    guard let router else { return }
    guard let location else {
      errorKey = "current_location_unknown_error_title"
      return
    }
    cancel()
    self.destination = destination
    isFollowingTrack = false
    phase = .building
    let start = location.coordinate
    queue.async {
      let result = router.buildRoute(from: start, to: destination.coordinate, type: destination.type)
      let latLons = router.routeLatLons
      let distance = router.routeDistanceMeters, time = router.routeTimeSeconds
      DispatchQueue.main.async {
        guard self.destination == destination, self.phase == .building else { return }
        self.didBuild(result, latLons: latLons, distance: distance, time: time)
      }
    }
  }

  /// Guidance along a track, like a route.
  func follow(track parts: [WatchPolyline], name: String, type: WatchRouteType) {
    guard let router else { return }
    let latLons = parts.reduce(into: Data()) { $0.append($1.coordinates) }
    guard let last = parts.last?.latLons.last else { return }
    cancel()
    destination = Destination(name: name, coordinate: CLLocationCoordinate2D(latitude: last.0, longitude: last.1),
                              type: type)
    isFollowingTrack = true
    phase = .building
    queue.async {
      router.followTrackLatLons(latLons, type: type)
      let distance = router.routeDistanceMeters, time = router.routeTimeSeconds
      DispatchQueue.main.async {
        self.didBuild(.success, latLons: latLons, distance: distance, time: time)
      }
    }
  }

  /// Trails of the map data around the point, the nearest first.
  func trails(near center: CLLocationCoordinate2D) async -> [WatchTrail] {
    guard let router else { return [] }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.trails(near: center, radiusMeters: Constants.trailsRadius)) }
    }
  }

  func lines(of trail: WatchTrail) async -> [WatchPolyline] {
    guard let router else { return [] }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.lines(of: trail).map { WatchPolyline(coordinates: $0) }) }
    }
  }

  func start() {
    guard phase == .preview else { return }
    phase = .navigating
  }

  func cancel() {
    router?.cancel()
    let router = router
    queue.async { router?.clearRoute() }
    phase = .idle
    destination = nil
    route = nil
    details = nil
  }

  func update(_ location: CLLocation) {
    guard phase == .navigating, let router, !isUpdating else { return }
    isUpdating = true
    queue.async {
      let state = router.update(with: location)
      DispatchQueue.main.async {
        self.isUpdating = false
        guard self.phase == .navigating, let state else { return }
        self.didUpdate(state, location: location)
      }
    }
  }

  private func didBuild(_ result: WatchRouteResult, latLons: Data?, distance: Double, time: Double) {
    guard result == .success, let latLons else {
      if result != .cancelled {
        errorKey = Self.errorKey(result)
        logger.warning("No route: \(result.rawValue)")
      }
      phase = .idle
      destination = nil
      return
    }
    route = WatchPolyline(coordinates: latLons)
    distanceMeters = distance
    timeSeconds = time
    phase = .preview
  }

  private func didUpdate(_ state: WatchNavigationState, location: CLLocation) {
    if state.finished {
      cancel()
      return
    }
    details = WatchNavigationDetails(turn: WatchTurn(rawValue: state.turn) ?? .none,
                                     roundaboutExit: state.roundaboutExit > 0 ? state.roundaboutExit : nil,
                                     // Off the route the distance is to a turn the user is not heading to.
                                     distanceToTurn: state.onRoute
                                       ? WatchDistance(value: state.distanceToTurnMeters, unit: .meters) : nil,
                                     nextStreet: state.nextStreet.isEmpty ? nil : state.nextStreet,
                                     remainingDistance: WatchDistance(value: state.distanceToEndMeters, unit: .meters),
                                     remainingTimeSeconds: Int(state.timeToEndSeconds))
    distanceMeters = state.distanceToEndMeters
    timeSeconds = state.timeToEndSeconds
    let now = Date()
    if !isFollowingTrack, state.offRouteCount >= Constants.offRouteLimit,
       now.timeIntervalSince(lastRebuild) > Constants.rebuildInterval, let destination {
      lastRebuild = now
      rebuild(to: destination, from: location)
    }
  }

  private func rebuild(to destination: Destination, from location: CLLocation) {
    guard let router else { return }
    let start = location.coordinate
    queue.async {
      let result = router.buildRoute(from: start, to: destination.coordinate, type: destination.type)
      let latLons = router.routeLatLons
      DispatchQueue.main.async {
        guard self.phase == .navigating, result == .success, let latLons else { return }
        self.route = WatchPolyline(coordinates: latLons)
      }
    }
  }

  private static func errorKey(_ result: WatchRouteResult) -> String {
    switch result {
    case .needMoreMaps: "routing_requires_all_map"
    case .startNotFound: "dialog_routing_start_not_determined"
    case .endNotFound: "dialog_routing_end_not_determined"
    case .routeNotFound: "dialog_routing_unable_locate_route"
    case .success, .cancelled, .error: "dialog_routing_system_error"
    @unknown default: "dialog_routing_system_error"
    }
  }
}
