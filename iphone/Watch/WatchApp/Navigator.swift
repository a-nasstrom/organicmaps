import CoreLocation
import os
import WatchKit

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

  /// A workout running: along a route, or without one, with the start to come back to.
  struct Activity {
    var start: Date
    var type: WatchRouteType
    /// Where it started, to go back there; set at the first position when unknown at the start.
    var startCoordinate: CLLocationCoordinate2D?
    /// Started without a route, as the phone's track recording: its way may be saved as a track.
    var isRecording = false
    /// On the approach to the route's start, not measured: the workout begins there (the user's choice).
    var waitsForRoute = false
  }

  /// A point the route goes through before its finish, as the phone's intermediate points.
  struct Stop: Identifiable, Equatable {
    let id = UUID()
    var name: String
    var coordinate: CLLocationCoordinate2D

    static func == (lhs: Stop, rhs: Stop) -> Bool { lhs.id == rhs.id }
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
    /// The pause after a rebuild, by the rebuilds in a row that found no route, as Ferrostar backs off: where
    /// there is no road, the battery is not spent on tries of up to 30 s each. A next try also waits for the
    /// user to move on (our choice of the pauses and the distance).
    static let rebuildPauses: [TimeInterval] = [10, 30, 60, 120]
    static let retryMeters = 50.0
    /// "Stop reached" and "Route start" stay over the next turn this long.
    static let stopReachedSeconds = 4.0
    static let approachInWorkoutKey = "WatchApproachInWorkout"
    /// Trails nearby are searched this far.
    static let trailsRadius = 5000.0
    static let routeTypeKey = "WatchRouteType"
  }

  /// The way of travel of the last route, for the next one.
  var preferredType: WatchRouteType {
    WatchRouteType(rawValue: UserDefaults.standard.integer(forKey: Constants.routeTypeKey)) ?? .pedestrian
  }

  /// Where the planned route starts from: the chosen point, or the user's position.
  private var planningStart: CLLocation? {
    guard phase != .navigating, let startPoint else { return lastLocation }
    return CLLocation(latitude: startPoint.coordinate.latitude, longitude: startPoint.coordinate.longitude)
  }

  @Published private(set) var phase = Phase.idle {
    didSet {
      if phase == .navigating {
        isAppending = false
      }
    }
  }

  /// The workout of a navigation or of a free walk or ride; nil when none runs.
  @Published private(set) var activity: Activity?
  @Published private(set) var destination: Destination?
  /// The stops not passed yet, in their order.
  @Published private(set) var stops: [Stop] = []
  /// Where the planned route starts when not at the user's position, as the phone's "Route from".
  @Published private(set) var startPoint: Stop?
  /// The finish chosen while no start is known: the route is built once the start is chosen.
  @Published private(set) var waitingDestination: Destination?
  @Published private(set) var route: WatchPolyline?
  /// The approach from the user to the route's start when it is far (over 60 m), guided before the route and
  /// not counted in it: its line, length and time.
  @Published private(set) var approach: WatchPolyline?
  @Published private(set) var approachDistanceMeters = 0.0
  @Published private(set) var approachTimeSeconds = 0.0
  /// Navigating along the approach, before the route's start.
  @Published private(set) var isOnApproach = false
  /// "Route start" for a few seconds at the route's start after the approach.
  @Published private(set) var isRouteStarted = false
  /// The workout measured from the user's start, the approach in it; otherwise from the route's start (the
  /// user's choice, kept).
  @Published var includesApproachInWorkout: Bool = UserDefaults.standard.bool(forKey: Constants.approachInWorkoutKey) {
    didSet { UserDefaults.standard.set(includesApproachInWorkout, forKey: Constants.approachInWorkoutKey) }
  }

  @Published private(set) var distanceMeters = 0.0
  @Published private(set) var timeSeconds = 0.0
  /// Heights along the route, when the maps have them.
  @Published private(set) var elevation: WatchElevation?
  /// The surfaces and kinds of ways of the route, as route planners show them before the start.
  @Published private(set) var composition: WatchRouteComposition?
  @Published private(set) var details: WatchNavigationDetails?
  /// A new route is being built from the user's position after leaving the route.
  @Published private(set) var isRerouting = false
  /// Going along the route the wrong way: "turn around" instead of the next turn.
  @Published private(set) var isWrongWay = false
  /// Off the route for sure: the direction to the point of the route ahead to rejoin it, degrees clockwise from
  /// the north; nil on the route.
  @Published private(set) var rejoinCourse: Double?
  /// A stop was just reached, as the phone tells it: shown for a few seconds instead of the next turn.
  @Published private(set) var isStopReached = false
  private var stopReachedTask: Task<Void, Never>?

  /// From the position the GPS gave to the route's line, while the GPS's error explains the difference: the map
  /// shows the arrow on the route, along it.
  struct RouteSnap: Equatable {
    var latitudeOffset: Double
    var longitudeOffset: Double
    /// The route's direction there, degrees clockwise from the north; negative going the wrong way.
    var course: Double
  }

  @Published private(set) var routeSnap: RouteSnap?
  /// The summary of a navigation just ended, shown until dismissed.
  @Published var arrival: WorkoutSummary?
  /// The summary of a track recording just ended, to save its way as a track.
  @Published var recording: WorkoutSummary?
  /// The navigations done, newest first; nil while they are read.
  @Published private(set) var history: [WorkoutSummary]?
  /// The localization key of the last failure.
  @Published var errorKey: String?

  /// Maps the route needs that are not on the watch: those without which it could not be built, or those a
  /// track or a trail crosses. Taken off as they arrive; then the route is built again by itself.
  struct MissingMaps: Equatable {
    var ids: [String]
    /// The route could not be built: the screen of the maps shows instead of the route.
    var blocksRoute: Bool
  }

  @Published private(set) var missingMaps: MissingMaps?
  /// The last route asked for, built again when its missing maps arrive.
  private var retryBuild: (() -> Void)?

  /// The maps' screen is closed without them: the route is not built again.
  func dismissMissingMaps() {
    missingMaps = nil
    retryBuild = nil
  }

  private let queue = DispatchQueue(label: "app.organicmaps.watch.route", qos: .userInitiated)
  /// Keeps the guidance running with the screen off.
  let workout = WorkoutSession()
  /// The spoken instructions.
  let voice = VoiceGuide(language: VoiceGuide.voiceLocale())
  /// Along the GPS positions since the start, for when Health does not measure the workout.
  @Published private(set) var traveledMeters = 0.0
  private var router: WatchRouter?
  private var isFollowingTrack = false
  /// When the last rebuild ended, where, and the rebuilds in a row that found no route.
  private var lastRebuild = Date.distantPast
  private var lastRebuildLocation: CLLocation?
  private var rebuildFailures = 0
  private var isUpdating = false
  private var lastLocation: CLLocation?
  private var startDate = Date()
  /// The length of the route at the start, for the summary.
  private var startDistance = 0.0
  /// For the summary's charts.
  private var recorder = WorkoutRecorder()
  /// The positions that make the workout's way.
  private var workoutRoute: WatchWorkoutRoute?
  /// A route back to the start goes at once, without its preview.
  private var startsWhenBuilt = false
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "route")

  init() {
    workout.onSystemEnd = { [weak self] in self?.stop() }
    Task {
      let history = await Task.detached(priority: .utility) { WorkoutSummary.loadAll() }.value
      self.history = history + (self.history ?? []).filter { new in !history.contains { $0.id == new.id } }
    }
  }

  func delete(_ summary: WorkoutSummary) {
    summary.delete()
    history?.removeAll { $0.id == summary.id }
  }

  /// Called when the map loads and when its maps change.
  func mapsDidChange(_ map: WatchMapCore) {
    let router = router ?? WatchRouter(map: map.map)
    if self.router == nil {
      let locale = VoiceGuide.voiceLocale()
      queue.async { router.setVoiceLocale(locale) }
      // The user's pace from the last routes, on foot and by bicycle.
      for bicycle in [false, true] {
        if let pace = UserDefaults.standard.string(forKey: Self.paceKey(bicycle: bicycle)) {
          router.setPace(pace, bicycle: bicycle)
        }
      }
    }
    self.router = router
    let countries = map.countryIds
    queue.async { router.setCountries(countries) }
    guard var missing = missingMaps else { return }
    missing.ids.removeAll { countries.contains($0) }
    guard missing.ids.isEmpty else {
      missingMaps = missing
      return
    }
    missingMaps = nil
    // Built again once they are all there: after the router has them (its queue is serial).
    if missing.blocksRoute ? phase == .idle : phase == .preview {
      retryBuild?()
    }
  }

  /// A route to the destination through the stops. While navigating, the new route is followed at once.
  func build(to destination: Destination, from location: CLLocation?, stops: [Stop] = []) {
    lastTrail = nil
    lastTrack = nil
    let wasNavigating = phase == .navigating
    UserDefaults.standard.set(destination.type.rawValue, forKey: Constants.routeTypeKey)
    let points = stops.map { CLLocation(latitude: $0.coordinate.latitude, longitude: $0.coordinate.longitude) }
    // From a start chosen on the map, the way there from the user is the approach.
    let user = startPoint != nil && phase != .navigating ? lastLocation?.coordinate : nil
    retryBuild = { [weak self] in self?.build(to: destination, from: location, stops: stops) }
    build(destination, isTrack: false, from: location, missing: { router, start in
      router.missingMaps(from: start, via: points, to: destination.coordinate)
    }) { router, start in
      let result = router.buildRoute(from: start, via: points, to: destination.coordinate, type: destination.type)
      if result == .success, let user {
        _ = router.buildApproach(from: user)
      }
      return result
    }
    if phase == .building {
      self.stops = stops
      startsWhenBuilt = wasNavigating
    }
  }

  /// While navigating, places do not change the route: no new start, stops or finish; the route is stopped and
  /// planned again for that. Its stops can only be taken out, to skip them.
  var canChangeRoute: Bool {
    phase != .navigating
  }

  /// A planned route of points, not along a track or a trail, takes stops, as on the phone.
  var canAddStop: Bool {
    phase == .preview && !isFollowingTrack && destination != nil
  }

  /// While planning, the route grows point by point, as the phone's "Add destination": the point is the new
  /// finish, the old one its last stop.
  var canAppendDestination: Bool {
    phase == .preview && !isFollowingTrack && destination != nil
  }

  /// Chosen from the route's overview: the next points chosen on the map or found go after the finish, until
  /// the user is done.
  @Published var isAppending = false

  func appendDestination(name: String, coordinate: CLLocationCoordinate2D) {
    guard canAppendDestination, let destination else { return }
    build(to: Destination(name: name, coordinate: coordinate, type: destination.type), from: planningStart,
          stops: stops + [Stop(name: destination.name, coordinate: destination.coordinate)])
  }

  /// The letter of a stop on the map and in the route's points: A is the start, the stops B, C and on.
  static func letter(ofStop index: Int) -> String {
    let letters = Array("BCDEFGHIJKLMNOPQRSTUVWXYZ")
    return index < letters.count ? String(letters[index]) : "\(index + 2)"
  }

  /// The stop goes after the others, before the finish, as the phone's "Add stop".
  func addStop(name: String, coordinate: CLLocationCoordinate2D) {
    guard canAddStop, let destination else { return }
    build(to: destination, from: planningStart, stops: stops + [Stop(name: name, coordinate: coordinate)])
  }

  func removeStop(_ stop: Stop) {
    guard phase == .preview || phase == .navigating, !isFollowingTrack, let destination else { return }
    build(to: destination, from: planningStart, stops: stops.filter { $0 != stop })
  }

  /// The stop goes earlier (a negative offset) or later on the way, as the phone's route points are dragged.
  func moveStop(_ stop: Stop, by offset: Int) {
    guard canAddStop, let destination, let index = stops.firstIndex(of: stop) else { return }
    let target = index + offset
    guard stops.indices.contains(target) else { return }
    var moved = stops
    moved.swapAt(index, target)
    build(to: destination, from: planningStart, stops: moved)
  }

  /// A round trip: the finish where it starts, through stops.
  private var isLoop: Bool {
    guard let destination, let start = planningStart, stops.count > 1 else { return false }
    let sameStartMeters = 30.0
    return start.distance(from: CLLocation(latitude: destination.coordinate.latitude,
                                           longitude: destination.coordinate.longitude)) < sameStartMeters
  }

  /// The finish moves there and the stops stay, as the phone's "Route to" with a route.
  func changeDestination(to destination: Destination) {
    guard canChangeRoute else { return }
    // Without the user's position the finish waits for a start chosen on the map, as the phone asks.
    guard planningStart != nil else {
      waitingDestination = destination
      return
    }
    waitingDestination = nil
    build(to: destination, from: planningStart, stops: canAddStop ? stops : [])
  }

  /// A point of the planned route within the radius: a stop, or the start when chosen on the map.
  enum PointKind {
    case start
    case stop
    case finish
  }

  /// A point of the planned route within the radius: the start chosen on the map, a stop or the finish. While
  /// navigating, a stop, to skip it, as the phone's "Remove stop".
  func routePoint(near coordinate: CLLocationCoordinate2D, radiusMeters: Double) -> (stop: Stop, kind: PointKind)? {
    guard !isFollowingTrack else { return nil }
    let tap = CLLocation(latitude: coordinate.latitude, longitude: coordinate.longitude)
    var points = stops.map { ($0, PointKind.stop) }
    if let startPoint {
      points.append((startPoint, .start))
    }
    if phase == .preview, let destination {
      points.append((Stop(name: destination.name, coordinate: destination.coordinate), .finish))
    }
    return points
      .map { point in (point, tap.distance(from: CLLocation(latitude: point.0.coordinate.latitude,
                                                            longitude: point.0.coordinate.longitude))) }
      .filter { $0.1 <= radiusMeters }
      .min { $0.1 < $1.1 }
      .map { (stop: $0.0.0, kind: $0.0.1) }
  }

  /// Without its finish the route ends at its last stop, as when the phone's finish is removed; without
  /// stops the finish is chosen again.
  func removeFinish() {
    guard phase == .preview, !isFollowingTrack, let destination else { return }
    guard let last = stops.last else {
      dropRoute()
      return
    }
    build(to: Destination(name: last.name, coordinate: last.coordinate, type: destination.type), from: planningStart,
          stops: Array(stops.dropLast()))
  }

  /// The route is planned from the point, as the phone's "Route from"; nil plans it from the user again.
  /// Without a finish yet, the point waits for one.
  func setStart(_ point: Stop?) {
    guard phase != .navigating else { return }
    startPoint = point
    if destination == nil, let waitingDestination {
      self.waitingDestination = nil
      build(to: waitingDestination, from: planningStart)
      return
    }
    if let destination, phase == .preview || phase == .building, !isFollowingTrack {
      build(to: destination, from: planningStart, stops: stops)
    }
  }

  /// The planned route for another way of travel, as the phone's tabs of route types.
  func setType(_ type: WatchRouteType) {
    guard var destination, destination.type != type, phase == .preview || phase == .building else { return }
    UserDefaults.standard.set(type.rawValue, forKey: Constants.routeTypeKey)
    if let lastTrack {
      follow(track: lastTrack.parts, name: lastTrack.name, type: type, from: planningStart)
    } else if let lastTrail {
      follow(trail: lastTrail.trail, type: type, from: planningStart, entry: lastTrail.entry,
             reverse: lastTrail.reverse)
    } else {
      destination.type = type
      build(to: destination, from: planningStart, stops: stops)
    }
  }

  /// A route of points from a chosen start goes the other way, as the phone's swap button.
  var canSwap: Bool {
    startPoint != nil && !isFollowingTrack && destination != nil && phase == .preview
  }

  func swapStartAndFinish() {
    guard canSwap, let startPoint, let destination else { return }
    self.startPoint = Stop(name: destination.name, coordinate: destination.coordinate)
    build(to: Destination(name: startPoint.name, coordinate: startPoint.coordinate, type: destination.type),
          from: planningStart, stops: stops.reversed())
  }

  /// Guidance along a track as the phone gives it: an approach to its first point, then hints where it bends.
  func follow(track parts: [WatchPolyline], name: String, type: WatchRouteType, from location: CLLocation?) {
    lastTrail = nil
    lastTrack = (parts, name)
    let latLons = parts.reduce(into: Data()) { $0.append($1.coordinates) }
    guard let last = parts.last?.latLons.last else { return }
    let destination = Destination(name: name, coordinate: CLLocationCoordinate2D(latitude: last.0, longitude: last.1),
                                  type: type)
    retryBuild = { [weak self] in self?.follow(track: parts, name: name, type: type, from: location) }
    build(destination, isTrack: true, from: location, missing: { router, _ in
      router.missingMaps(alongLatLons: latLons)
    }) { router, start in
      router.followTrack(latLons: latLons, from: start, type: type)
    }
  }

  /// Guidance along the trail with its heights, as the phone follows a selected one: from the point the
  /// user tapped on it (`entry`), in its direction or reversed; without an entry, from its end nearer to the
  /// user.
  func follow(trail: WatchTrail, type: WatchRouteType, from location: CLLocation?,
              entry: CLLocationCoordinate2D? = nil, reverse: Bool = false) {
    // The finish is known once the route is built.
    let destination = Destination(name: trail.name, coordinate: kCLLocationCoordinate2DInvalid, type: type)
    lastTrail = (trail, entry, reverse)
    lastTrack = nil
    retryBuild = { [weak self] in
      self?.follow(trail: trail, type: type, from: location, entry: entry, reverse: reverse)
    }
    build(destination, isTrack: true, from: location) { router, start in
      router.follow(trail: trail, from: start, entry: entry ?? kCLLocationCoordinate2DInvalid, reverse: reverse,
                    type: type)
    }
  }

  /// The trail being followed, to build it the other way.
  private var lastTrail: (trail: WatchTrail, entry: CLLocationCoordinate2D?, reverse: Bool)?

  /// Whether the route is along a trail and can go the other way, as the phone's reverse button.
  var canReverse: Bool {
    (lastTrail != nil || lastTrack != nil || isLoop) && phase == .preview
  }

  /// The track being followed, to follow it the other way.
  private var lastTrack: (parts: [WatchPolyline], name: String)?

  func reverse() {
    guard let destination, phase == .preview else { return }
    // A loop goes round the other way: through its stops in reverse.
    if isLoop, lastTrack == nil, lastTrail == nil {
      build(to: destination, from: planningStart, stops: stops.reversed())
      return
    }
    if let lastTrack {
      follow(track: lastTrack.parts.reversed().map { WatchPolyline(latLons: $0.latLons.reversed()) },
             name: lastTrack.name, type: destination.type, from: planningStart)
      return
    }
    guard let lastTrail else { return }
    follow(trail: lastTrail.trail, type: destination.type, from: planningStart, entry: lastTrail.entry,
           reverse: !lastTrail.reverse)
  }

  /// `missing` tells the maps the route needs when it cannot be built without them.
  private func build(_ destination: Destination, isTrack: Bool, from location: CLLocation?,
                     missing: (@Sendable (WatchRouter, CLLocationCoordinate2D) -> [String])? = nil,
                     _ body: @escaping @Sendable (WatchRouter, CLLocationCoordinate2D) -> WatchRouteResult) {
    guard let router else { return }
    guard let location else {
      errorKey = "current_location_unknown_error_title"
      return
    }
    dropRoute()
    missingMaps = nil
    self.destination = destination
    isFollowingTrack = isTrack
    phase = .building
    let start = location.coordinate
    queue.async {
      let result = body(router, start)
      // Before the start, as the phone asks for the maps along a route: those it needs, or those a track leaves.
      let missingIds = switch result {
      case .success: router.missingMapsAlongRoute
      case .needMoreMaps: missing?(router, start) ?? []
      default: [String]()
      }
      let route = Route(latLons: router.routeLatLons, distance: router.routeDistanceMeters,
                        time: router.routeTimeSeconds, elevation: router.routeElevation,
                        composition: router.routeComposition, approachLatLons: router.approachLatLons,
                        approachDistance: router.approachDistanceMeters, approachTime: router.approachTimeSeconds)
      DispatchQueue.main.async {
        guard self.destination == destination, self.phase == .building else { return }
        self.didBuild(result, route: route, missing: missingIds)
      }
    }
  }

  /// Trails of the map data around the point, the nearest first.
  func trails(near center: CLLocationCoordinate2D, radiusMeters: Double = Constants.trailsRadius) async -> [WatchTrail] {
    guard let router else { return [] }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.trails(near: center, radiusMeters: radiusMeters)) }
    }
  }

  /// Round trips from the start about this long and hard, the best first; `progress` on the router's queue.
  /// `bearing` in degrees clockwise from the north, nil for any direction.
  func loops(from start: CLLocationCoordinate2D, type: WatchRouteType, lengthMeters: Double, grade: Int,
             bearing: Double?, progress: @escaping (Double) -> Void) async -> [WatchLoop] {
    guard let router else { return [] }
    let maxCount = 3
    return await withCheckedContinuation { continuation in
      queue.async {
        continuation.resume(returning: router.loops(from: start, type: type, lengthMeters: lengthMeters, grade: grade,
                                                    bearing: bearing ?? -1, maxCount: maxCount, progress: progress))
      }
    }
  }

  func cancelLoops() {
    router?.cancel()
  }

  func lines(of trail: WatchTrail) async -> [WatchPolyline] {
    guard let router else { return [] }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.lines(of: trail).map { WatchPolyline(coordinates: $0) }) }
    }
  }

  /// Heights along the trail, nil when the maps have none; with the tapped point marked on them.
  func elevation(of trail: WatchTrail, entry: CLLocationCoordinate2D? = nil) async -> WatchElevation? {
    guard let router else { return nil }
    let entry = entry ?? kCLLocationCoordinate2DInvalid
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.elevation(of: trail, entry: entry)) }
    }
  }

  /// What a recorded way went along: its surfaces and kinds of ways, matched to the roads.
  func composition(of track: WatchPolyline) async -> WatchRouteComposition? {
    guard let router else { return nil }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.composition(ofTrack: track.coordinates)) }
    }
  }

  /// The way done on the route's elevation chart, to mark the position on it.
  var passedMeters: Double? {
    guard phase == .navigating, let total = elevation?.distances.last?.doubleValue else { return nil }
    return min(max(total - distanceMeters, 0), total)
  }

  /// The active energy so far: measured by the watch, otherwise estimated from the way done.
  var energyKcal: Double? {
    workout.metrics.energyKcal ?? recorder.samples.estimatedEnergyKcal(
      type: activity?.type ?? destination?.type ?? .pedestrian, profile: workout.profile
    )
  }

  /// When the navigation started, for its workout metrics.
  /// The start, moved on by the time paused: the time since it is the moving time.
  var startTime: Date? { activity.map { $0.start.addingTimeInterval(pausedSeconds) } }

  /// The moving time at a moment; it stands still while paused.
  func elapsedSeconds(at now: Date) -> Double {
    guard let startTime else { return 0 }
    return max((pauseStart ?? now).timeIntervalSince(startTime), 0)
  }

  // MARK: Auto-pause, laps, back at the start

  static let autoPauseKey = "WatchAutoPause"
  /// Laps are counted only when asked: a hiking tool, most walks need none.
  static let lapsKey = "WatchLaps"
  /// Laps counted in this workout: the Lap button shows.
  @Published private(set) var countsLaps = false
  @Published private(set) var isPaused = false
  private var pausedSeconds = 0.0
  private var pauseStart: Date?
  private var autoPause: WatchAutoPause?
  private var laps: WatchLaps?
  private var handLaps: [WorkoutLap] = []
  /// A lap just ended: shown a few seconds over the map, with a tap.
  @Published private(set) var lapNotice: WatchLap?
  private var lapNoticeTask: Task<Void, Never>?
  private var backAtStart: WatchBackAtStart?
  private var pauseTicker: Task<Void, Never>?
  /// A free workout back at its start: the end is offered.
  @Published var isOfferingEndAtStart = false

  /// Auto-pause walking and riding, not hiking (a trail or a track followed: stops to look around are part of
  /// it, as Garmin's hiking leaves it off) nor driving; as set.
  private func setUpWorkoutEvents(type: WatchRouteType) {
    pausedSeconds = 0
    pauseStart = nil
    isPaused = false
    handLaps = []
    lapNotice = nil
    isOfferingEndAtStart = false
    backAtStart = nil
    let enabled = UserDefaults.standard.object(forKey: Self.autoPauseKey) as? Bool ?? true
    autoPause = enabled && (type == .bicycle || (type == .pedestrian && !isFollowingTrack))
      ? WatchAutoPause(bicycle: type == .bicycle) : nil
    // Standing, the GPS is silent: the stop is seen by the time without positions.
    pauseTicker?.cancel()
    pauseTicker = autoPause.map { autoPause in
      Task { [weak self] in
        while !Task.isCancelled {
          try? await Task.sleep(for: .seconds(2))
          guard let self, activity != nil else { return }
          if autoPause.tick(at: .now) == .paused {
            setPaused(true, at: .now)
          }
        }
      }
    }
    let countsLaps = UserDefaults.standard.bool(forKey: Self.lapsKey)
    laps = countsLaps && type != .car ? WatchLaps(unitMeters: MapModel.isImperial ? 1609.344 : 1000) : nil
    self.countsLaps = laps != nil
  }

  private func handleWorkoutEvents(_ location: CLLocation) {
    switch autoPause?.update(with: location) {
    case .paused: setPaused(true, at: location.timestamp)
    case .resumed: setPaused(false, at: location.timestamp)
    default: break
    }
    if !isPaused, let lap = laps?.update(meters: traveledMeters, seconds: elapsedSeconds(at: location.timestamp)) {
      tell(lap)
    }
    // A free workout, not a route: offered to end back at its start.
    guard activity?.isRecording == true, phase == .idle, let start = activity?.startCoordinate else { return }
    if backAtStart == nil {
      backAtStart = WatchBackAtStart(start: start)
    }
    if backAtStart?.update(at: location.coordinate, seconds: elapsedSeconds(at: location.timestamp)) == true {
      WKInterfaceDevice.current().play(Tap.arrival)
      isOfferingEndAtStart = true
    }
  }

  private func setPaused(_ paused: Bool, at date: Date) {
    guard paused != isPaused else { return }
    isPaused = paused
    if paused {
      pauseStart = date
      workout.pause()
      WKInterfaceDevice.current().play(.stop)
    } else {
      pausedSeconds += date.timeIntervalSince(pauseStart ?? date)
      pauseStart = nil
      workout.resume()
      WKInterfaceDevice.current().play(.start)
    }
  }

  /// A lap by hand, as the Workout app's double tap: ends here.
  func markLap() {
    guard activity != nil, let laps else { return }
    let lap = laps.mark(meters: traveledMeters, seconds: elapsedSeconds(at: .now))
    handLaps.append(WorkoutLap(meters: lap.meters, seconds: lap.seconds))
    tell(lap)
  }

  private func tell(_ lap: WatchLap) {
    WKInterfaceDevice.current().play(Tap.ahead)
    lapNotice = lap
    lapNoticeTask?.cancel()
    lapNoticeTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(6))
      guard !Task.isCancelled else { return }
      self?.lapNotice = nil
    }
  }

  /// Measured by the workout, or along the GPS positions when Health does not allow it.
  var traveledDistance: Double {
    workout.metrics.distanceMeters ?? traveledMeters
  }

  func start() {
    guard phase == .preview, let destination, destination.type.isNavigable else { return }
    // The guidance goes from the user: to a start chosen on the map by the approach.
    startPoint = nil
    phase = .navigating
    // The finish after the sunset, as planned: told at the start.
    toldLight = .day
    checkDaylight(force: true)
    // The maps a track leaves are not asked for on the way.
    dismissMissingMaps()
    isOnApproach = approach != nil
    // A route taken during a workout goes on with it. With an approach, the workout begins at the route's start
    // unless the user takes the approach in.
    if activity == nil {
      beginActivity(type: destination.type, routeDistance: distanceMeters,
                    waitsForRoute: approach != nil && !includesApproachInWorkout)
    }
    // The first instruction right away, not at the next position.
    if let lastLocation {
      update(lastLocation)
    }
  }

  /// A workout without a route, as the Workout app's: its start is kept to go back there.
  func startWorkout(type: WatchRouteType) {
    guard activity == nil else { return }
    cancel()
    beginActivity(type: type, routeDistance: 0)
    activity?.isRecording = true
  }

  private func beginActivity(type: WatchRouteType, routeDistance: Double, waitsForRoute: Bool = false) {
    startDate = .now
    activity = Activity(start: startDate, type: type, startCoordinate: lastLocation?.coordinate,
                        waitsForRoute: waitsForRoute)
    startDistance = routeDistance
    traveledMeters = 0
    workoutRoute = WatchWorkoutRoute(type: type)
    recorder = WorkoutRecorder()
    setUpWorkoutEvents(type: type)
    // The Action button of Apple Watch Ultra marks a place during any workout of the app.
    RecordWorkoutIntent.offerMarkingPlaces()
    if !waitsForRoute {
      record(lastLocation, force: true)
    }
    // The session keeps the guidance going with the wrist down; the measuring waits for the route's start.
    // Without one (driving, the ruler) the background location keeps it going.
    if let kind = healthWorkoutKind(outdoors: MapModel.isOutdoorsSaved) {
      workout.start(for: kind, collecting: !waitsForRoute)
    }
  }

  private func endActivity() {
    pauseTicker?.cancel()
    pauseTicker = nil
    savePace(force: true)
    workout.stop()
    activity = nil
  }

  /// Far enough from the start to go back there.
  var canGoBackToStart: Bool {
    guard let start = activity?.startCoordinate, let lastLocation else { return false }
    let minDistance = 50.0
    return lastLocation.distance(from: CLLocation(latitude: start.latitude, longitude: start.longitude)) > minDistance
  }

  /// Guidance back to where the workout started, as the Compass app's Backtrack: the same way along the
  /// recorded positions, or the shortest route. The workout goes on and ends there.
  func backToStart(sameWay: Bool) {
    guard let activity, let start = activity.startCoordinate else { return }
    let name = L("watch_start_point")
    if sameWay, recorder.latLons.count > 1 {
      var way = Array(recorder.latLons.reversed())
      // From the recorded point nearest to the user among the last ones, not back to the last one.
      if let lastLocation {
        let recent = way.prefix(50).enumerated().min { lhs, rhs in
          lastLocation.distance(from: CLLocation(latitude: lhs.element.0, longitude: lhs.element.1))
            < lastLocation.distance(from: CLLocation(latitude: rhs.element.0, longitude: rhs.element.1))
        }
        if let recent, recent.offset > 0, way.count - recent.offset > 1 {
          way.removeFirst(recent.offset)
        }
      }
      follow(track: [WatchPolyline(latLons: way)], name: name, type: activity.type, from: lastLocation)
    } else {
      build(to: Destination(name: name, coordinate: start, type: activity.type), from: lastLocation)
    }
    // Set after the build began: it drops the previous route with its flags.
    startsWhenBuilt = phase == .building
  }

  /// Ends the navigation on the way with its summary, as the watch's Workout app ends a workout.
  func stop() {
    if activity != nil {
      WKInterfaceDevice.current().play(.stop)
      arrival = summary(reached: false)
      endActivity()
    }
    cancel()
  }

  /// Asked before the navigation stops, as the Workout app's "End Workout Confirmation".
  static let stopConfirmationKey = "WatchStopConfirmation"

  private func summary(reached: Bool) -> WorkoutSummary {
    record(lastLocation, force: true)
    let metrics = workout.metrics
    let samples = recorder.samples
    let heartRates = samples.compactMap(\.heartRate)
    // The heights recorded on the way; without them the route's, without what is left of it on the way.
    let climbs = WorkoutSummary.climbs(of: samples)
    let ascent = climbs?.ascent ?? elevation.map {
      reached ? $0.ascent : max($0.ascent - (details?.remainingAscent ?? 0), 0)
    }
    let summary = WorkoutSummary(reached: reached, name: destination?.name ?? "",
                                 routeType: (activity?.type ?? destination?.type ?? .pedestrian).rawValue,
                                 start: startDate, end: .now,
                                 distanceMeters: metrics.distanceMeters
                                   ?? (reached ? max(traveledMeters, startDistance) : traveledMeters),
                                 ascentMeters: ascent, descentMeters: climbs?.descent, steps: metrics.steps,
                                 energyKcal: metrics.energyKcal ?? samples.estimatedEnergyKcal(
                                   type: activity?.type ?? destination?.type ?? .pedestrian,
                                   profile: workout.profile
                                 ),
                                 averageHeartRate: metrics.averageHeartRate
                                   ?? (heartRates.isEmpty ? nil : heartRates.reduce(0, +) / Double(heartRates.count)),
                                 maxHeartRate: metrics.maxHeartRate ?? heartRates.max(),
                                 samples: samples, track: WatchPolyline(latLons: recorder.latLons),
                                 pausedSeconds: pausedSeconds + (pauseStart.map { Date.now.timeIntervalSince($0) } ?? 0),
                                 laps: handLaps.isEmpty ? nil : handLaps)
    summary.save()
    history?.insert(summary, at: 0)
    recording = activity?.isRecording == true && summary.track.latLons.count > 1 ? summary : nil
    return summary
  }

  /// A point for the summary's charts: the heights of the GPS when it measures them well, otherwise of the
  /// route's elevation chart at the position.
  // MARK: Ahead

  /// The user's marks for the places ahead, as interleaved latitudes and longitudes and their names: set by the
  /// app as its library changes.
  var aheadMarks: (latLons: Data, names: [String]) = (Data(), [])
  /// What lies ahead on the route, ordered along it (wearable::route_ahead): found once a route is kept.
  @Published private(set) var ahead: [WatchAheadPoint] = []
  /// A place ahead came near: shown a few seconds, with a tap.
  @Published private(set) var nearAhead: WatchAheadPoint?
  private var toldAhead = Set<Int>()
  private var nearAheadTask: Task<Void, Never>?

  private func findAhead() {
    guard let router else { return }
    let marks = aheadMarks
    let stops = stops.map { CLLocation(latitude: $0.coordinate.latitude, longitude: $0.coordinate.longitude) }
    queue.async {
      let points = router.ahead(markLatLons: marks.latLons, markNames: marks.names, stops: stops)
      DispatchQueue.main.async {
        self.ahead = points
        self.toldAhead = []
      }
    }
  }

  /// Within 100 m of a place ahead (our choice: some steps before, as the turn's notice on foot): a tap and its
  /// name; each once. The stops and the finish have their own notices.
  private func tellNearAhead() {
    guard let passed = passedMeters else { return }
    let nearMeters = 100.0
    for (index, point) in ahead.enumerated() where !toldAhead.contains(index) {
      let left = point.routeMeters - passed
      // Ordered along the route: the rest is farther.
      guard left <= nearMeters else { break }
      toldAhead.insert(index)
      // Passed already (a rebuild, a jump of the position): not told.
      guard left > -20, point.kind != .stop, point.kind != .finish else { continue }
      if Self.turnHaptics {
        WKInterfaceDevice.current().play(Tap.ahead)
      }
      nearAhead = point
      nearAheadTask?.cancel()
      nearAheadTask = Task { [weak self] in
        try? await Task.sleep(for: .seconds(6))
        guard !Task.isCancelled else { return }
        self?.nearAhead = nil
      }
    }
  }

  /// The way to a place ahead from the position: meters, seconds by the route's times, and the climbing.
  // MARK: Daylight

  /// The finish after the sunset or in the dark, by the arrival at the user's pace; nil in the day.
  @Published private(set) var daylightWarning: DaylightWarning?
  /// A warning newly worse while navigating: shown a few seconds over the map, with a tap.
  @Published private(set) var daylightNotice: DaylightWarning?
  private var lastDaylightCheck = Date.distantPast
  /// The worst light told on this way: at its start, then only a worse one.
  private var toldLight = WatchArrivalLight.day
  private var daylightNoticeTask: Task<Void, Never>?

  /// The time the sun is weighed at.
  static var now: Date {
    Date()
  }

  /// Where the user is, for the time to the sunset.
  var position: CLLocationCoordinate2D? {
    lastLocation?.coordinate
  }

  /// Weighs the arrival against the sunset at the finish: when a route is kept and each minute on the way. On
  /// the way a worse one is told once (our choice: a tap and 8 s over the map, as a place ahead).
  private func checkDaylight(force: Bool = false) {
    guard force || Date().timeIntervalSince(lastDaylightCheck) >= 60 else { return }
    lastDaylightCheck = Date()
    guard let finish = route?.latLons.last, destination?.type != .ruler else {
      daylightWarning = nil
      return
    }
    let coordinate = CLLocationCoordinate2D(latitude: finish.0, longitude: finish.1)
    let left = timeSeconds + (phase == .preview ? approachTimeSeconds : 0)
    let now = Self.now
    let light = WatchDaylight.arrivalLight(at: coordinate, arrival: now.addingTimeInterval(left), now: now)
    let warning = light == .day ? nil
      : DaylightWarning(light: light, sunset: WatchDaylight.sunset(at: coordinate, now: now))
    daylightWarning = warning
    guard phase == .navigating, let warning, warning.light.rawValue > toldLight.rawValue else { return }
    toldLight = warning.light
    if Self.turnHaptics {
      WKInterfaceDevice.current().play(Tap.ahead)
    }
    daylightNotice = warning
    daylightNoticeTask?.cancel()
    daylightNoticeTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(8))
      guard !Task.isCancelled else { return }
      self?.daylightNotice = nil
    }
  }

  /// The pace learned on the way, kept for the next routes: saved each minute and at the end.
  private static func paceKey(bicycle: Bool) -> String {
    bicycle ? "WatchPace.bicycle" : "WatchPace.foot"
  }

  private var lastPaceSave = Date.distantPast

  private func savePace(force: Bool = false) {
    guard let router, force || Date().timeIntervalSince(lastPaceSave) >= 60 else { return }
    lastPaceSave = Date()
    for bicycle in [false, true] {
      UserDefaults.standard.set(router.pace(bicycle: bicycle), forKey: Self.paceKey(bicycle: bicycle))
    }
  }

  /// The way to a place ahead from the position: meters, seconds at the user's pace on the way's grades, and
  /// the climbing.
  func way(to point: WatchAheadPoint) -> (meters: Double, seconds: Double, ascent: Double)? {
    guard let passed = passedMeters, let router else { return nil }
    let ascent = elevation.map {
      WatchRouter.ascent(distances: $0.distances, altitudes: $0.altitudes, from: passed, to: point.routeMeters)
    } ?? 0
    return (point.routeMeters - passed, router.personalSeconds(from: passed, to: point.routeMeters), ascent)
  }

  /// The workout's samples so far, for its live charts.
  var samples: [WorkoutSample] { recorder.samples }

  /// Live values of the workout for its metric pages, from the samples as they come.
  private(set) var currentSpeed: Double?
  private(set) var currentAltitude: Double?
  private(set) var climbs: (ascent: Int, descent: Int)?

  /// The pages' kind of workout: on foot along a trail or a track, or with the outdoors style, a hike.
  func workoutKind(outdoors: Bool) -> WatchWorkoutKind {
    switch activity?.type ?? destination?.type ?? .pedestrian {
    case .bicycle: .ride
    case .car: .drive
    default: isFollowingTrack || outdoors ? .hike : .walk
    }
  }

  /// The kind saved to Health as a workout: none when driving nor along a ruler's straight lines, as on Wear OS.
  func healthWorkoutKind(outdoors: Bool) -> WatchWorkoutKind? {
    let kind = workoutKind(outdoors: outdoors)
    return kind == .drive || (activity?.type ?? destination?.type) == .ruler ? nil : kind
  }

  private var liveSamplesCount = 0

  private func updateLiveValues() {
    let samples = recorder.samples
    // A sample every few seconds: the values change with them only.
    guard samples.count != liveSamplesCount else { return }
    liveSamplesCount = samples.count
    // The last half minute and a little: the core needs a sample at least that long ago.
    let recent = samples.suffix(20)
    currentSpeed = WatchMetrics.currentSpeed(times: recent.map { NSNumber(value: $0.time) },
                                             distances: recent.map { NSNumber(value: $0.distance) })?.doubleValue
    currentAltitude = samples.last?.altitude
    climbs = WorkoutSummary.climbs(of: samples)
  }

  private func record(_ location: CLLocation?, force: Bool = false) {
    let maxVerticalAccuracy = 20.0
    let altitude: Double? = if let location, location.verticalAccuracy > 0,
                               location.verticalAccuracy <= maxVerticalAccuracy {
      location.altitude
    } else {
      passedMeters.flatMap { routeAltitude(at: $0) }
    }
    // The moving time: the splits' and charts' time without the stops auto-paused.
    recorder.add(WorkoutSample(time: elapsedSeconds(at: .now), distance: traveledDistance,
                               altitude: altitude, heartRate: workout.metrics.heartRate),
                 at: location?.coordinate, force: force)
    updateLiveValues()
  }

  private func routeAltitude(at distance: Double) -> Double? {
    guard let elevation else { return nil }
    let distances = elevation.distances.map(\.doubleValue)
    let altitudes = elevation.altitudes.map(\.doubleValue)
    guard let next = distances.firstIndex(where: { $0 >= distance }) else { return altitudes.last }
    guard next > 0 else { return altitudes.first }
    let span = distances[next] - distances[next - 1]
    let t = span > 0 ? (distance - distances[next - 1]) / span : 1
    return altitudes[next - 1] + (altitudes[next] - altitudes[next - 1]) * t
  }

  /// Drops the route and its start; a workout goes on until it stops.
  func cancel() {
    savePace(force: true)
    dropRoute()
    dismissMissingMaps()
    startPoint = nil
    waitingDestination = nil
    isAppending = false
  }

  private func dropRoute() {
    voice.reset()
    daylightWarning = nil
    daylightNotice = nil
    toldLight = .day
    ahead = []
    nearAhead = nil
    startsWhenBuilt = false
    router?.cancel()
    let router = router
    queue.async { router?.clearRoute() }
    phase = .idle
    destination = nil
    route = nil
    elevation = nil
    composition = nil
    details = nil
    isRerouting = false
    isWrongWay = false
    rejoinCourse = nil
    routeSnap = nil
    approach = nil
    approachDistanceMeters = 0
    approachTimeSeconds = 0
    isOnApproach = false
    routeStartedTask?.cancel()
    isRouteStarted = false
    stopReachedTask?.cancel()
    isStopReached = false
    rebuildFailures = 0
    lastRebuild = .distantPast
    stops = []
  }

  func update(_ location: CLLocation) {
    // The way: accurate positions, not jumps faster than the way of travel (WatchWorkoutRoute), for the
    // distance done and the route saved with the workout.
    let maxAccuracy = 30.0
    // Not on the approach that the workout does not take in.
    let measures = activity != nil && activity?.waitsForRoute != true
    if measures, let workoutRoute, workoutRoute.add(location) {
      traveledMeters = workoutRoute.distanceMeters
      workout.addRoute(location)
    }
    lastLocation = location
    if measures {
      if activity?.startCoordinate == nil, location.horizontalAccuracy <= maxAccuracy {
        activity?.startCoordinate = location.coordinate
      }
      record(location)
      handleWorkoutEvents(location)
    }
    guard phase == .navigating, let router, !isUpdating else { return }
    isUpdating = true
    let followsTrack = isFollowingTrack
    queue.async {
      router.followsTrack = followsTrack
      let state = router.update(with: location)
      DispatchQueue.main.async {
        self.isUpdating = false
        guard self.phase == .navigating, let state else { return }
        self.didUpdate(state, location: location)
      }
    }
  }

  private struct Route: Sendable {
    var latLons: Data?
    var distance: Double
    var time: Double
    var elevation: WatchElevation?
    var composition: WatchRouteComposition?
    var approachLatLons: Data?
    var approachDistance = 0.0
    var approachTime = 0.0
  }

  private func didBuild(_ result: WatchRouteResult, route: Route, missing: [String]) {
    guard result == .success, let latLons = route.latLons else {
      if result == .needMoreMaps, !missing.isEmpty {
        missingMaps = MissingMaps(ids: missing, blocksRoute: true)
      } else if result != .cancelled {
        errorKey = Self.errorKey(result)
        logger.warning("No route: \(result.rawValue)")
      }
      phase = .idle
      destination = nil
      startsWhenBuilt = false
      return
    }
    missingMaps = missing.isEmpty ? nil : MissingMaps(ids: missing, blocksRoute: false)
    let polyline = WatchPolyline(coordinates: latLons)
    if let last = polyline.latLons.last {
      destination?.coordinate = CLLocationCoordinate2D(latitude: last.0, longitude: last.1)
    }
    self.route = polyline
    findAhead()
    defer { checkDaylight(force: true) }
    distanceMeters = route.distance
    timeSeconds = route.time
    elevation = route.elevation
    composition = route.composition
    approach = route.approachLatLons.map { WatchPolyline(coordinates: $0) }
    approachDistanceMeters = route.approachDistance
    approachTimeSeconds = route.approachTime
    phase = .preview
    if startsWhenBuilt {
      startsWhenBuilt = false
      start()
    }
  }

  private func didUpdate(_ state: WatchNavigationState, location: CLLocation) {
    if state.finished {
      let arrivedText = router?.arrivedVoiceText ?? ""
      WKInterfaceDevice.current().play(Tap.arrival)
      arrival = summary(reached: true)
      endActivity()
      cancel()
      // After the navigation is over, which silences what was being said on the way.
      voice.say(arrivedText)
      return
    }
    if state.stopReached, !stops.isEmpty {
      stops.removeFirst()
      WKInterfaceDevice.current().play(Tap.arrival)
      isStopReached = true
      stopReachedTask?.cancel()
      stopReachedTask = Task { [weak self] in
        try? await Task.sleep(for: .seconds(Constants.stopReachedSeconds))
        guard !Task.isCancelled else { return }
        self?.isStopReached = false
      }
    }
    if state.notice == .routeStart {
      didReachRouteStart(at: location)
    }
    isOnApproach = state.onApproach
    isWrongWay = state.wrongWay
    rejoinCourse = state.offRoute && state.rejoinCourse >= 0 ? state.rejoinCourse : nil
    routeSnap = state.snapped
      ? RouteSnap(latitudeOffset: state.shownCoordinate.latitude - location.coordinate.latitude,
                  longitudeOffset: state.shownCoordinate.longitude - location.coordinate.longitude,
                  course: state.wrongWay ? -1 : state.routeCourse)
      : nil
    let turn = WatchTurn(rawValue: state.turn) ?? .none
    playNotice(state.notice, turn: turn)
    voice.say(state.voiceText)
    details = WatchNavigationDetails(turn: turn,
                                     roundaboutExit: state.roundaboutExit > 0 ? state.roundaboutExit : nil,
                                     // Off the route the distance is to a turn the user is not heading to.
                                     distanceToTurn: state.onRoute
                                       ? WatchDistance(value: state.distanceToTurnMeters, unit: .meters) : nil,
                                     nextStreet: state.nextStreet.isEmpty ? nil : state.nextStreet,
                                     // On the approach, what is left of it to the route's start.
                                     remainingDistance: WatchDistance(value: state.onApproach
                                       ? state.toStartMeters : state.distanceToEndMeters, unit: .meters),
                                     remainingTimeSeconds: Int(state.onApproach ? state.toStartSeconds : state.timeToEndSeconds),
                                     thenTurn: WatchTurn(rawValue: state.thenTurn).flatMap { $0 == .none ? nil : $0 },
                                     completion: state.completion,
                                     // Off the route for sure, not a position of drift: the way to rejoin it ahead.
                                     distanceToRoute: state.offRoute
                                       ? WatchDistance(value: state.rejoinDistanceMeters, unit: .meters) : nil,
                                     remainingAscent: state.onApproach
                                       ? nil : remainingAscent(distanceToEnd: state.distanceToEndMeters),
                                     toStart: state.onApproach ? true : nil)
    // The route's own numbers wait for its start.
    if !state.onApproach {
      distanceMeters = state.distanceToEndMeters
      timeSeconds = state.timeToEndSeconds
      tellNearAhead()
      savePace()
      checkDaylight()
    }
    // Off the approach for sure: a new approach from here, the route kept; tracks and trails too.
    if state.onApproach, state.offRoute, !isRerouting, canRebuildNow(at: location) {
      rebuildApproach(from: location)
      return
    }
    // Off the route for sure (the core's rule: some 10 s and some way off it, not drift), as the phone rebuilds.
    if !isFollowingTrack, !isRerouting, state.offRoute, let destination,
       Date().timeIntervalSince(lastRebuild) > Constants.rebuildPauses[min(rebuildFailures,
                                                                           Constants.rebuildPauses.count - 1)],
       rebuildFailures == 0 || lastRebuildLocation.map({ location.distance(from: $0) >= Constants.retryMeters }) ?? true {
      rebuild(to: destination, from: location)
    }
  }

  /// The climbing left on the route, by its elevation chart, counted as its total: changes under 5 m are
  /// noise.
  private func remainingAscent(distanceToEnd: Double) -> Int? {
    guard let elevation, let total = elevation.distances.last?.doubleValue else { return nil }
    let threshold = 5.0
    let passed = total - distanceToEnd
    var ascent = 0.0
    var reference: Double?
    for (distance, altitude) in zip(elevation.distances, elevation.altitudes) where distance.doubleValue >= passed {
      let height = altitude.doubleValue
      guard let ref = reference else {
        reference = height
        continue
      }
      if abs(height - ref) > threshold {
        ascent += max(height - ref, 0)
        reference = height
      }
    }
    return Int(ascent.rounded())
  }

  /// The taps before turns, instead of the phone's voice instructions.
  static let turnHapticsKey = "WatchTurnHaptics"
  static var turnHaptics: Bool {
    UserDefaults.standard.object(forKey: turnHapticsKey) as? Bool ?? true
  }

  /// The taps on the wrist by their meaning.
  enum Tap {
    static let approaching = WKHapticType.click
    static let left = WKHapticType.navigationLeftTurn
    static let right = WKHapticType.navigationRightTurn
    static let otherTurn = WKHapticType.navigationGenericManeuver
    static let turnAround = WKHapticType.retry
    static let routeStart = WKHapticType.start
    static let offRoute = WKHapticType.failure
    static let backOnRoute = WKHapticType.directionUp
    static let arrival = WKHapticType.success
    /// A place ahead is near: a gentle tap, not a turn's.
    static let ahead = WKHapticType.notification
  }

  /// Taps on the wrist before a turn, as the phone speaks: a light one some hundreds of meters before, the
  /// one of the turn's side at the turn.
  private func playNotice(_ notice: WatchTurnNotice, turn: WatchTurn) {
    guard Self.turnHaptics else { return }
    let device = WKInterfaceDevice.current()
    switch notice {
    case .approaching:
      device.play(Tap.approaching)
    case .turn:
      switch turn {
      case .left, .sharpLeft, .slightLeft, .uTurnLeft, .exitHighwayLeft: device.play(Tap.left)
      case .right, .sharpRight, .slightRight, .uTurnRight, .exitHighwayRight: device.play(Tap.right)
      default: device.play(Tap.otherTurn)
      }
    case .turnAround:
      device.play(Tap.turnAround)
    case .routeStart:
      device.play(Tap.routeStart)
    case .offRoute:
      device.play(Tap.offRoute)
    case .backOnRoute:
      device.play(Tap.backOnRoute)
    case .none:
      break
    @unknown default:
      break
    }
  }

  /// Whether the pause after the last rebuild is over, after failures longer and after some way.
  private func canRebuildNow(at location: CLLocation) -> Bool {
    Date().timeIntervalSince(lastRebuild) > Constants.rebuildPauses[min(rebuildFailures, Constants.rebuildPauses.count - 1)]
      && (rebuildFailures == 0 || lastRebuildLocation.map { location.distance(from: $0) >= Constants.retryMeters } ?? true)
  }

  /// At the route's start after the approach: told, the approach gone, the workout measured from here unless
  /// it took the approach in.
  private func didReachRouteStart(at location: CLLocation) {
    approach = nil
    isRouteStarted = true
    routeStartedTask?.cancel()
    routeStartedTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(Constants.stopReachedSeconds))
      guard !Task.isCancelled else { return }
      self?.isRouteStarted = false
    }
    if activity?.waitsForRoute == true {
      startDate = .now
      activity?.start = startDate
      activity?.waitsForRoute = false
      activity?.startCoordinate = location.coordinate
      traveledMeters = 0
      if let type = activity?.type {
        workoutRoute = WatchWorkoutRoute(type: type)
      }
      recorder = WorkoutRecorder()
      record(location, force: true)
      workout.beginCollecting()
    }
  }

  private var routeStartedTask: Task<Void, Never>?

  /// A new approach from where the user is to the route's start, the route kept.
  private func rebuildApproach(from location: CLLocation) {
    guard let router else { return }
    let user = location.coordinate
    isRerouting = true
    voice.say(router.recalculatingVoiceText)
    queue.async {
      let result = router.buildApproach(from: user)
      let latLons = router.approachLatLons
      DispatchQueue.main.async {
        guard self.phase == .navigating else { return }
        self.isRerouting = false
        self.lastRebuild = Date()
        self.lastRebuildLocation = location
        guard result == .success else {
          self.rebuildFailures += 1
          return
        }
        self.rebuildFailures = 0
        self.approach = latLons.map { WatchPolyline(coordinates: $0) }
        self.update(location)
      }
    }
  }

  private func rebuild(to destination: Destination, from location: CLLocation) {
    guard let router else { return }
    let start = location.coordinate
    let points = stops.map { CLLocation(latitude: $0.coordinate.latitude, longitude: $0.coordinate.longitude) }
    isRerouting = true
    voice.say(router.recalculatingVoiceText)
    queue.async {
      let result = router.buildRoute(from: start, via: points, to: destination.coordinate, type: destination.type)
      let route = Route(latLons: router.routeLatLons, distance: router.routeDistanceMeters,
                        time: router.routeTimeSeconds, elevation: router.routeElevation,
                        composition: router.routeComposition)
      DispatchQueue.main.async {
        guard self.phase == .navigating else { return }
        self.isRerouting = false
        self.lastRebuild = Date()
        self.lastRebuildLocation = location
        guard result == .success, let latLons = route.latLons else {
          self.rebuildFailures += 1
          self.logger.info("No route back: \(result.rawValue), \(self.rebuildFailures) in a row")
          return
        }
        self.rebuildFailures = 0
        self.route = WatchPolyline(coordinates: latLons)
        self.findAhead()
        self.elevation = route.elevation
        self.composition = route.composition
        self.update(location)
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
