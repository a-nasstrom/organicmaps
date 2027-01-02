import Accessibility
import CoreLocation
import CoreMotion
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

  /// A workout running: along a route, or without one.
  struct Activity {
    var start: Date
    var type: WatchRouteType
    /// Chosen at the start, kept by the journal: its pages, Health kind and auto-pause, never the map's style (C0-7).
    var kind: WatchWorkoutKind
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

    var location: CLLocation {
      CLLocation(latitude: coordinate.latitude, longitude: coordinate.longitude)
    }

    static func == (lhs: Stop, rhs: Stop) -> Bool { lhs.id == rhs.id }
  }

  struct Destination: Equatable {
    var name: String
    var coordinate: CLLocationCoordinate2D
    var type: WatchRouteType
    /// Of a way back, what the history calls the outing, as without it: not "Start" nor "Mark 1".
    var outingName: String?
    /// Of a way back, the mark it leads to, 0 for the start: whether the outing ends there (WatchWorkout.endsAtArrival).
    var backMark: Int?
    /// "To here" of a trail while its start is not known: its nearest point then is the finish.
    var trail: WatchTrail?
    /// The place asked for, once the route is built: it ends on the way there, maybe some meters off.
    var asked: CLLocationCoordinate2D?

    static func == (lhs: Destination, rhs: Destination) -> Bool {
      lhs.name == rhs.name && lhs.type == rhs.type && lhs.coordinate.latitude == rhs.coordinate.latitude &&
        lhs.coordinate.longitude == rhs.coordinate.longitude
    }
  }

  private enum Constants {
    /// "Stop reached" and "Route start" stay over the next turn this long.
    static let stopReachedSeconds = 4.0
    /// "Already on the trail" stays as "Point reached".
    static let onTrailSeconds = 6.0
    static let positionWaitSeconds = 120.0
    static let approachPositionKey = "WatchApproachPosition"
    static let approachInWorkoutKey = "WatchApproachInWorkout"
    /// Trails nearby are searched this far.
    static let trailsRadius = 5000.0
    static let routeTypeKey = "WatchRouteType"
  }

  /// The way of travel of the last route, for the next one.
  var preferredType: WatchRouteType {
    WatchRouteType(kept: UserDefaults.standard.integer(forKey: Constants.routeTypeKey)) ?? .pedestrian
  }

  /// Where the planned route starts from: the chosen point, or the user's position.
  private var planningStart: CLLocation? {
    guard phase != .navigating, let startPoint else { return lastLocation }
    return CLLocation(latitude: startPoint.coordinate.latitude, longitude: startPoint.coordinate.longitude)
  }

  @Published private(set) var phase = Phase.idle {
    didSet {
      if phase == .navigating {
        wantedEnd = nil
      }
      if phase == .idle, oldValue == .building || oldValue == .preview {
        pointsLeft = routePoints
      }
    }
  }

  /// The workout of a navigation or of a free walk or ride; nil when none runs.
  @Published private(set) var activity: Activity?
  @Published private(set) var destination: Destination?
  /// The stops not passed yet, in their order.
  @Published private(set) var stops: [Stop] = []
  /// The next stop, passed by and left behind: the map's card asks whether to skip it, until answered or until the user
  /// goes back to it (wearable::MissedStop).
  struct AskedStop: Equatable {
    let stop: Stop
    /// Straight to it.
    let meters: Double
  }

  @Published private(set) var askedStop: AskedStop?
  /// Where the planned route starts when not at the user's position, as the phone's "Route from".
  @Published private(set) var startPoint: Stop?
  /// The finish chosen while the user's position is not known: the route is built from the first one, or from a start
  /// chosen meanwhile.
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

  /// What is left as shown, off the route with the way back to it.
  @Published private(set) var distanceMeters = 0.0
  /// Moving time, at the user's pace.
  @Published private(set) var timeSeconds = 0.0
  /// To the finish with the user's rests, the approach included (wearable::Guidance's arrival; before the start the
  /// route's and the approach's time with them): the arrival is now + this.
  @Published private(set) var arrivalSeconds = 0.0
  /// Of the route itself from the user's point on it: the way done along it.
  private var routeLeftMeters = 0.0
  /// The route's whole length, as built: a track has no heights to take it from.
  private var routeMeters = 0.0
  /// Heights along the route, when the maps have them.
  @Published private(set) var elevation: WatchElevation?
  /// The surfaces and kinds of ways of the route, as route planners show them before the start.
  @Published private(set) var composition: WatchRouteComposition?
  @Published private(set) var details: WatchNavigationDetails?
  /// A new route is being built from the user's position after leaving the route.
  @Published private(set) var isRerouting = false
  /// No way back was found six times in a row (wearable::RouteRebuild): still tried after the longest pause and some
  /// way moved; `retryRebuild` tries at once.
  @Published private(set) var couldNotRebuild = false
  /// `couldNotRebuild` because the watch has no map here: "No map here: the route cannot be rebuilt" (run G1).
  @Published private(set) var isNoMapToRebuild = false
  /// Going along the route the wrong way: "turn around" instead of the next turn.
  @Published private(set) var isWrongWay = false
  /// The next turn in full, not only its sign: near it, or a few seconds after it was told (the core's rule, by the
  /// guidance's state); false without guidance.
  @Published private(set) var isTurnPanelDue = false
  /// For the panel: how far the route is, from the first position off it; nil on it and where another way is no mistake.
  @Published private(set) var metersToRoute: Double?
  /// Off the route for sure: the direction to the point of the route ahead to rejoin it, degrees clockwise from
  /// the north; nil on the route.
  @Published private(set) var rejoinCourse: Double?
  /// A stop was just reached, as the phone tells it, or a mark the way back led to: shown for a few seconds instead of
  /// the next turn.
  enum Reached: String {
    case stop = "watch_stop_reached"
    case mark = "trip_finished"
  }

  @Published private(set) var reached: Reached?
  private var reachedTask: Task<Void, Never>?

  /// From the position the GPS gave to the route's line, while the GPS's error explains the difference: the map
  /// shows the arrow on the route, along it.
  struct RouteSnap: Equatable {
    var latitudeOffset: Double
    var longitudeOffset: Double
    /// The way the user goes along the route there, degrees clockwise from the north: the route's, or back.
    var course: Double
    /// Of an earlier position, the guidance waits: its course turns nothing.
    var isHeld = false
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

    /// Nil when all of them are on the watch.
    func without(_ countries: [String]) -> MissingMaps? {
      let left = ids.filter { !countries.contains($0) }
      return left.isEmpty ? nil : MissingMaps(ids: left, blocksRoute: blocksRoute)
    }
  }

  @Published private(set) var missingMaps: MissingMaps?
  /// The last route asked for, built again when its missing maps arrive.
  private var retryBuild: (() -> Void)?

  /// The maps' screen is closed without them: the route is not built again; the one planned before it stays.
  func dismissMissingMaps() {
    missingMaps = planned?.missingMaps
    retryBuild = planned?.retryBuild
  }

  /// A route as it was asked for.
  private struct Asked {
    var destination: Destination
    var stops: [Stop] = []
    var startPoint: Stop?
    var loop: WatchLoop?
    var isFollowingTrack = false
    var trail: (trail: WatchTrail, entry: CLLocationCoordinate2D?, reverse: Bool)?
    var track: (parts: [WatchPolyline], name: String)?
    var isTrackNamed = false
    var followsFromStart = false
    var isUnderWay = false
    var missingMaps: MissingMaps?
    var retryBuild: (() -> Void)?
    /// From a start chosen while the user's position was not known: the way there from them is still to be found.
    var needsApproach = false
  }

  /// The route planned: the way again when another asked for in its place does not come. Its line and numbers stay
  /// meanwhile.
  private var planned: Asked?
  /// Asked for on the way (back to a mark or the start), followed at once when it is built: until then all is of the
  /// route followed, which goes on when this one does not come.
  @Published private var coming: Asked?
  /// Of the route planned while another is built in its place: it alone is on the map meanwhile.
  @Published private(set) var replacedPoints: (stops: [Stop], start: Stop?)?

  private let queue = DispatchQueue(label: "app.organicmaps.watch.route", qos: .userInitiated)
  /// Keeps the guidance running with the screen off.
  let workout = WorkoutSession()
  /// 3, 2, 1 before a recording or a navigation the user starts.
  let countdown = StartCountdown()
  /// The spoken instructions.
  let voice = VoiceGuide(language: VoiceGuide.voiceLocale())
  /// Along the GPS positions since the start, as the core's session counts the way.
  @Published private(set) var traveledMeters = 0.0
  private var router: WatchRouter?
  private(set) var isFollowingTrack = false
  /// When the route is built anew from where the user is: the core's pauses and give-up (wearable::RouteRebuild).
  private let rebuildPolicy = WatchRouteRebuild()
  private let missedStop = WatchMissedStop()
  /// The route on without these stops is being built: the old one is followed until it is there.
  private var leaving: [Stop] = []
  private var isNextLeaving: Bool { stops.first.map(leaving.contains) ?? false }
  /// Of the route planned or followed: what was asked for the one before it is not its answer.
  private var routeNumber = 0
  /// Of the last build asked for by the user: an earlier one's result is not its.
  private var buildNumber = 0
  private var isUpdating = false
  /// A position that came while the guidance was busy with the last one: guided by next.
  private var waitingLocation: CLLocation?
  private var lastLocation: CLLocation?
  /// Go waits for a recent position (run G5), told as "Waiting for GPS…" with a cancel (`cancelWaitingForPosition`):
  /// a fresh one is asked for and starts it.
  @Published private(set) var isWaitingForPosition = false
  /// The wait is of a pressed Go: leaving the planned route cancels it, not a recovered or handed over route's.
  @Published private(set) var isWaitingAfterGo = false
  private var positionWaitStart: ContinuousClock.Instant?
  private var positionWaitTask: Task<Void, Never>?
  private var startDate = Date()
  /// The workout's state from its journaled inputs (wearable::WorkoutSession): its time, way, laps, samples and
  /// live values; nil without a workout and on the approach it does not take in.
  private var core: WatchWorkout? {
    didSet { updateAltimeter() }
  }

  /// The barometer's air pressure for the core's height and climb (wearable::Barometer), while the core records.
  private let altimeter = CMAltimeter()
  private var isAltimeterRunning = false
  /// The core's check of a stop by the GPS's silence, and the journal's flush each half minute.
  private var coreTicker: Task<Void, Never>?
  /// The positions the core kept for the way, to go back along them.
  private var wayLatLons: [(Double, Double)] = []
  private var lastSampleCount = -1
  /// The power plan's distance filter now: the stop waits longer for rarer positions.
  var distanceFilterMeters = 0.0
  /// The precise GPS rests (the user stands still): no position comes, and none is missed.
  var isGpsResting = false
  /// The motion coprocessor's last word, for a workout begun after it.
  private var isMotionStill: Bool?
  /// The followed line's length, for the progress along it journaled.
  private var followedLength: Double?
  /// A workout the killed app left, paused until the user continues it, saves it or deletes it.
  @Published private(set) var recovered: RecoveredWorkout?
  /// Continue of a recovered navigation found no route file and went on as a plain recording: told once by the screens
  /// (`takeRecoveredWithoutRoute`), cleared when read or when the workout ends.
  @Published private(set) var recoveredWithoutRoute = false

  /// Whether Continue went on without the route (`recoveredWithoutRoute`); read once, then cleared.
  func takeRecoveredWithoutRoute() -> Bool {
    defer { recoveredWithoutRoute = false }
    return recoveredWithoutRoute
  }

  /// The recovered workout's route, taken again once the user's position is known.
  @Published private var pendingRoute: FollowedRoute?
  /// Continue waits for the first position to take the recovered route up again: "Waiting for GPS…", not a plain
  /// recording (run 2 N5).
  var isWaitingToResume: Bool { pendingRoute != nil }
  /// The recovered navigation's line as it was kept, drawn from Continue until its route is built again at the first
  /// position, or the workout ends (as Wear's Navigator.recoveredLine).
  @Published private(set) var recoveredLine: WatchPolyline?
  /// With it, the way to the route's start of a navigation killed on it.
  @Published private(set) var recoveredApproach: WatchPolyline?
  /// The recovered route being built again, and one whose build failed: tried again by the rebuilds' pauses
  /// (wearable::RouteRebuild) while the workout goes on, as a route lost off it (review 5, P2-6).
  private var resumingRoute: FollowedRoute?
  private var failedResume: FollowedRoute?
  private var isRetryingResume = false
  /// A route back to the start goes at once, without its preview.
  private var startsWhenBuilt = false
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "route")

  init() {
    workout.onHeartRate = { [weak self] bpm in self?.core?.add(heartRate: bpm) }
    workout.onAccessAnswered = { [weak self] in self?.restartCoreIfUnmoved() }
    workout.workoutStart = { [weak self] in self?.core?.startDate }
    // Without the positions still held: they go to Health later or never.
    workout.workoutWay = { [weak self] in
      guard let self, let core else { return [] }
      return core.track(from: 0).dropLast(heldRoute.count)
    }
    // Paused or resumed from outside the app: the user's, as a pause by hand (the core's), not undone.
    workout.onPausedOutside = { [weak self] paused in
      guard let self, let core else { return }
      core.setPaused(paused)
      refreshWorkout()
    }
    Task {
      let history = await Task.detached(priority: .utility) { WorkoutSummary.loadAll() }.value
      self.history = history + (self.history ?? []).filter { new in !history.contains { $0.id == new.id } }
    }
  }

  func delete(_ summary: WorkoutSummary) {
    summary.delete()
    workout.delete(summary.id)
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
    let missingOfPlanned = planned?.missingMaps?.without(countries)
    planned?.missingMaps = missingOfPlanned
    guard let missing = missingMaps else { return }
    missingMaps = missing.without(countries)
    // Built again once they are all there: after the router has them (its queue is serial).
    if missingMaps == nil, phase == .preview || (missing.blocksRoute && !isBuilding) {
      retryBuild?()
    }
  }

  /// A route to the destination through the stops. While navigating, the new route is followed at once.
  /// `loop`: a round trip chosen from its list, not a change of the route planned. `knownRoads`: of a recovered route.
  func build(to destination: Destination, from location: CLLocation?, stops: [Stop] = [], loop: WatchLoop? = nil,
             knownRoads: String? = nil) {
    let points = stops.map { CLLocation(latitude: $0.coordinate.latitude, longitude: $0.coordinate.longitude) }
    // From a start chosen on the map, the way there from the user is the approach.
    let user = startPoint != nil && phase != .navigating ? lastLocation?.coordinate : nil
    let startPoint = startPoint
    var asked = Asked(destination: destination, stops: stops, startPoint: startPoint, loop: loop, retryBuild: { [weak self] in
      self?.startPoint = startPoint
      self?.build(to: destination, from: location, stops: stops, loop: loop, knownRoads: knownRoads)
    })
    asked.needsApproach = startPoint != nil && phase != .navigating && user == nil
    build(asked, isNewWay: loop != nil, from: location, missing: { router, start in
      router.missingMaps(from: start, via: points, to: destination.coordinate)
    }) { router, start in
      let result = router.buildRoute(from: start, via: points, to: destination.coordinate, type: destination.type,
                                     isGoingOn: false, knownRoads: knownRoads)
      if result == .success, let user {
        _ = router.buildApproach(from: user)
      }
      return result
    }
    if phase == .building, let location, recoveredLine == nil, planned == nil {
      plannedPoints = [location.coordinate] + stops.map(\.coordinate) + [destination.coordinate]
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

  /// The ends of a planned route of points are chosen from its overview, or only its start while the finish is to come.
  var canChooseEnds: Bool {
    canAddStop || (phase == .idle && startPoint != nil && waitingDestination == nil)
  }

  /// Of the route's overview or of a round trip to look for: the next place chosen is this end.
  @Published var wantedEnd: WatchRouteEnd?

  /// The place shown can be taken for the end wanted: a round trip is looked for beside any planned route.
  var canTakeWantedEnd: Bool {
    wantedEnd?.isOfLoop == true ? canChangeRoute : canChooseEnds
  }

  /// Of the round trip to look for: its start, nil for the user, and what it goes towards.
  @Published var loopStart: WatchRoutePoint?
  @Published var loopTowards: WatchRoutePoint?

  /// What the user's place is called while a route is planned with it.
  private static var myPlaceName: String { L("p2p_your_location") }

  /// Where the user is now.
  private var myPlace: WatchRoutePoint? {
    lastLocation.map { WatchRoutePoint(name: Self.myPlaceName, coordinate: $0.coordinate) }
  }

  private var routePoints: WatchRoutePoints {
    WatchRoutePoints(start: startPoint.map { WatchRoutePoint(name: $0.name, coordinate: $0.coordinate) },
                     stops: stops.map { WatchRoutePoint(name: $0.name, coordinate: $0.coordinate) },
                     finish: destination.map { WatchRoutePoint(name: $0.name, coordinate: $0.asked ?? $0.coordinate) })
  }

  /// To be kept among the tracks for another day: a route by its points, a round trip too. A track and a trail are there
  /// already, the ruler only measures.
  var canBeSaved: Bool {
    canAddStop && destination?.type.isNavigable == true
  }

  /// As the phone's (BookmarkManager::GenerateSavedRouteName): "from - to" without an end that has no name of its own,
  /// the user's place or bare coordinates; empty without both. A round trip by its title.
  var nameToSave: String {
    let points = loop == nil ? [routePoints.start, routePoints.finish] : [routePoints.finish]
    return points.compactMap { Self.ownName($0?.name) }
      .joined(separator: " - ")
  }

  /// Nil without a name of its own.
  var finishName: String? { Self.ownName(destination?.name) }

  /// Bare coordinates by their look: built or taken up after a kill, the finish stands on the road, some meters off the
  /// place they are of.
  private static func ownName(_ name: String?) -> String? {
    guard let name, !["", myPlaceName].contains(name), !AppModel.isCoordinatesText(name) else { return nil }
    return name
  }

  /// Of the planned route closed or not found, as they were then: the points it was made of are these on the map again.
  private var pointsLeft: WatchRoutePoints?

  func takePointsLeft() -> WatchRoutePoints? {
    defer { pointsLeft = nil }
    return pointsLeft
  }

  /// The bin of the finish: there is no route any more, its other points are left.
  func cancelWithoutFinish() {
    let points = routePoints
    cancel()
    pointsLeft = WatchRoutePoints(start: points.start, stops: points.stops, finish: nil)
  }

  /// One to remove: the user's place is none.
  func hasPoint(of end: WatchRouteEnd) -> Bool {
    switch end {
    case .start: startPoint != nil
    case .finish: destination != nil
    default: false
    }
  }

  func rows(of end: WatchRouteEnd, canLocate: Bool) -> [WatchEndRow] {
    (end.isOfLoop ? WatchRoutePoints(start: loopStart, stops: [], finish: nil) : routePoints)
      .rows(of: end, user: myPlace, canLocate: canLocate)
  }

  /// The core's rule (wearable::SetRouteEnd); picked: the place chosen on the map, found or of the marks.
  func setEnd(_ end: WatchRouteEnd, to choice: WatchEndChoice, picked: WatchRoutePoint? = nil) {
    wantedEnd = nil
    switch end {
    case .loopStart: loopStart = picked
    case .loopTowards: loopTowards = picked
    default: setRouteEnd(end, to: choice, picked: picked)
    }
  }

  private func setRouteEnd(_ end: WatchRouteEnd, to choice: WatchEndChoice, picked: WatchRoutePoint?) {
    guard canChooseEnds else { return }
    plan(routePoints.setting(end, to: choice, picked: picked, user: myPlace))
  }

  private func plan(_ points: WatchRoutePoints) {
    let type = destination?.type ?? preferredType
    let stops = points.stops.map { Stop(name: $0.name, coordinate: $0.coordinate) }
    startPoint = points.start.map { Stop(name: $0.name, coordinate: $0.coordinate) }
    if let finish = points.finish {
      plan(to: Destination(name: finish.name, coordinate: finish.coordinate, type: type), through: stops)
    }
  }

  /// The guidance starts: the user leaves the place that was theirs, it is told as what it is of the route.
  private func nameMyPlaces() {
    let start = startPoint == nil ? lastLocation?.coordinate : nil
    let isAtStart = { (place: CLLocationCoordinate2D) in start.map { WatchRoutePoints.isSamePlace($0, place) } == true }
    if let destination, destination.name == Self.myPlaceName {
      self.destination?.name = L(isAtStart(destination.coordinate) ? "watch_start_point" : "watch_finish")
    }
    stops = stops.map {
      guard $0.name == Self.myPlaceName else { return $0 }
      var stop = $0
      stop.name = isAtStart(stop.coordinate) ? L("watch_start_point") : AppModel.coordinatesText(stop.coordinate)
      return stop
    }
  }

  /// The end of the route to choose while the other is chosen, or the next destination while one is added.
  var wantedPoint: PointKind? {
    if let wantedEnd, wantedEnd.isOfLoop, canTakeWantedEnd {
      return wantedEnd == .loopStart ? .start : .finish
    }
    if waitingDestination != nil {
      return .start
    }
    if let wantedEnd, canChooseEnds {
      return wantedEnd == .start ? .start : .finish
    }
    return startPoint != nil && destination == nil && phase == .idle ? .finish : nil
  }

  /// The start of the route followed was marked on the map, A: its stops keep their letters on the way.
  private(set) var wasStartMarked = false

  /// The letter of a stop on the map and in the route's points (wearable::GetStopLetter).
  func letter(ofStop index: Int) -> String {
    WatchLists.letter(ofStop: UInt(index), isStartMarked: startPoint != nil || wasStartMarked)
  }

  /// On the map: the phone's color.
  static let stopArgb: UInt32 = 0xFFFF_9800

  func letter(of stop: Stop) -> String {
    stops.firstIndex(of: stop).map(letter(ofStop:)) ?? ""
  }

  /// The stop goes into the middle of the way, where it lengthens it least: the core's rule.
  func addStop(name: String, coordinate: CLLocationCoordinate2D) {
    guard canAddStop, let destination else { return }
    var added = stops
    let location = { (point: CLLocationCoordinate2D) in CLLocation(latitude: point.latitude, longitude: point.longitude) }
    let index = planningStart.map {
      WatchLists.index(ofStop: location(coordinate), among: stops.map { location($0.coordinate) }, from: $0,
                       to: location(destination.coordinate))
    }
    added.insert(Stop(name: name, coordinate: coordinate), at: index ?? stops.count)
    build(to: destination, from: planningStart, stops: added)
  }

  /// Planning, or navigating, to skip one: the core's rule.
  var canRemoveStop: Bool {
    coming == nil && MWMWatchMap.mayRemoveStop(isPlanned: phase == .preview, isFollowed: phase == .navigating,
                                               isAlongTrack: isFollowingTrack)
  }

  /// While navigating, on from where the user is, the way they go, through the rest of the stops. The old route is
  /// followed until the new one is there, and stays with its stops when none is found: the question about a stop passed
  /// by then stands again.
  func removeStop(_ stop: Stop) {
    guard canRemoveStop, let destination else { return }
    guard phase == .navigating, !isOnApproach, let location = lastLocation else {
      build(to: destination, from: planningStart, stops: stops.filter { $0 != stop })
      return
    }
    guard !leaving.contains(stop) else { return }
    let left = leaving + [stop]
    leaving = left
    askStop(from: location)
    isRerouting = true
    buildAnew(to: destination, from: location, stops: stops.filter { !left.contains($0) }, isGoingOn: true) {
      // Unless one more was taken out meanwhile: its route is without all of them.
      if left == self.leaving {
        self.didLeaveOut($0, route: $1, from: location)
      }
    }
  }

  /// The next stop, only while going: the finish is never skipped.
  var stopToSkip: Stop? {
    phase == .navigating && canRemoveStop && !isNextLeaving ? stops.first : nil
  }

  /// Of the button and the menu's row that skip it, and of the dimmed screen.
  var skipLabel: String? {
    (askedStop?.stop ?? stopToSkip).map { String(format: L("watch_skip_stop"), letter(of: $0)) }
  }

  func skipStop() {
    stopToSkip.map(removeStop)
  }

  private func didLeaveOut(_ result: WatchRouteResult, route: Route, from location: CLLocation) {
    let left = leaving
    leaving = []
    isRerouting = false
    guard result == .success, let latLons = route.latLons else {
      if result != .cancelled {
        errorKey = Self.errorKey(result)
      }
      askStop(from: lastLocation ?? location)
      return
    }
    let next = stops.first
    stops.removeAll(where: left.contains)
    if stops.first != next {
      missedStop.reset()
    }
    rebuildPolicy.reset()
    follow(route, along: latLons, from: location)
  }

  /// The user does not want to be asked about this stop.
  func keepAskedStop() {
    missedStop.close()
    askedStop = nil
  }

  private func askStop(from location: CLLocation) {
    let asked = missedStop.isAsked && !isNextLeaving ? stops.first : nil
    let next = asked.map { AskedStop(stop: $0, meters: $0.location.distance(from: location)) }
    if next != askedStop {
      askedStop = next
    }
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

  /// The round trip planned, until its points change.
  private(set) var loop: WatchLoop?

  /// The finish moves there and the stops stay, as the phone's "Route to" with a route.
  func changeDestination(to destination: Destination) {
    guard canChangeRoute else { return }
    plan(to: destination, through: canAddStop ? stops : [])
  }

  /// From the start chosen, or from the user: at once; without a position yet, once it is known.
  func plan(to destination: Destination, through stops: [Stop]) {
    guard planningStart != nil else {
      if phase != .idle {
        dropRoute()
      }
      self.stops = stops
      waitingDestination = destination
      return
    }
    build(to: destination, from: planningStart, stops: stops)
  }

  /// The other end of the way to the next place chosen: the finish while destinations are added, where a new start leads
  /// to, else the start chosen or the user; nil while it is not known.
  var wayFrom: CLLocationCoordinate2D? {
    switch wantedEnd {
    case .next: destination?.coordinate
    case .start: stops.first?.coordinate ?? destination?.coordinate
    case .loopTowards: loopStart?.coordinate ?? planningStart?.coordinate
    default: planningStart?.coordinate
    }
  }

  /// The trail's nearest point becomes the finish or the end wanted, as a place there, a new route by the trail's way of
  /// travel. False when the way comes from the trail itself: that is told, the route stays.
  func changeDestination(to trail: WatchTrail, at point: WatchTrailPoint) -> Bool {
    guard canChangeRoute else { return false }
    if wayFrom != nil, point.isOnTrail {
      tellOnTrail()
      return false
    }
    if let wantedEnd {
      setEnd(wantedEnd, to: .onMap, picked: WatchRoutePoint(name: trail.name, coordinate: point.coordinate))
    } else {
      let type = canAddStop ? destination?.type : nil
      changeDestination(to: Destination(name: trail.name, coordinate: point.coordinate,
                                        type: type ?? trail.kind.routeType, trail: planningStart == nil ? trail : nil))
    }
    return true
  }

  /// The trail's nearest point waited for is looked for.
  private var waitingTrailTask: Task<Void, Never>?

  /// The finish that waited for the start; of a trail its point nearest from there.
  private func buildWaiting() {
    guard let waiting = waitingDestination, let start = planningStart else { return }
    guard let trail = waiting.trail else {
      build(to: waiting, from: start, stops: stops)
      return
    }
    waitingTrailTask?.cancel()
    waitingTrailTask = Task { [weak self] in
      let point = await self?.point(of: trail, from: start.coordinate)
      guard !Task.isCancelled, let self else { return }
      waitingTrailTask = nil
      guard let point, waitingDestination?.trail === trail, phase == .idle else { return }
      if point.isOnTrail {
        waitingDestination = nil
        tellOnTrail()
      } else {
        build(to: Destination(name: waiting.name, coordinate: point.coordinate, type: waiting.type), from: start)
      }
    }
  }

  /// "To here" was asked of a trail the way comes from: told for a few seconds.
  @Published private(set) var isOnTrail = false
  private var onTrailTask: Task<Void, Never>?

  private func tellOnTrail() {
    isOnTrail = true
    onTrailTask?.cancel()
    onTrailTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(Constants.onTrailSeconds))
      guard !Task.isCancelled else { return }
      self?.isOnTrail = false
    }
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
    // Not those waiting for the position with their finish.
    var points = waitingDestination == nil ? stops.map { ($0, PointKind.stop) } : []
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
      let start = routePoints.start
      dropRoute()
      pointsLeft = WatchRoutePoints(start: start, stops: [], finish: nil)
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
    if destination == nil, waitingDestination != nil {
      buildWaiting()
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
      follow(track: lastTrack.parts, name: lastTrack.name, type: type, from: planningStart,
             fromStart: followsFromStart, isNewWay: false)
    } else if let lastTrail {
      follow(trail: lastTrail.trail, type: type, from: planningStart, entry: lastTrail.entry,
             reverse: lastTrail.reverse, fromStart: followsFromStart, isNewWay: false)
    } else {
      destination.type = type
      build(to: destination, from: planningStart, stops: stops)
    }
  }

  /// A route of points the other way round, by the core's rule (wearable::GetReversed): as the phone's swap of the start
  /// and the finish, from the user its points in reverse.
  private var pointsReversed: WatchRoutePoints? {
    isFollowingTrack ? nil : routePoints.reversed(user: myPlace)
  }

  /// Guidance along a track as the phone gives it: an approach to its first point, then hints where it bends.
  /// Without `approach`, entered straight from the user at its first point: a recovered navigation's line (C0-1).
  /// Not `isNamed`, a line taken over from the phone or recovered: its name is not that of the way.
  /// `startsAtOnce` starts the navigation once built, with no second tap (the phone's route, wearos F28).
  /// Without `fromStart`, a track far from the user at its start but near along it is entered at its nearest point
  /// (wearable::ChooseTrailEntry, run G3).
  func follow(track parts: [WatchPolyline], name: String, type: WatchRouteType, from location: CLLocation?,
              approach: Bool = true, startsAtOnce: Bool = false, fromStart: Bool = false, outingName: String? = nil,
              backMark: Int? = nil, isNewWay: Bool = true, isNamed: Bool = true, isUnderWay: Bool = false) {
    let latLons = parts.reduce(into: Data()) { $0.append($1.coordinates) }
    guard let last = parts.last?.latLons.last else { return }
    let destination = Destination(name: name, coordinate: CLLocationCoordinate2D(latitude: last.0, longitude: last.1),
                                  type: type, outingName: outingName, backMark: backMark)
    let retry = { [weak self] in
      guard let self else { return }
      follow(track: parts, name: name, type: type, from: location, approach: approach, fromStart: fromStart,
             outingName: outingName, backMark: backMark, isNewWay: isNewWay, isNamed: isNamed, isUnderWay: isUnderWay)
    }
    let asked = Asked(destination: destination, startPoint: startPoint, isFollowingTrack: true, track: (parts, name),
                      isTrackNamed: isNamed, followsFromStart: fromStart, isUnderWay: isUnderWay, retryBuild: retry)
    build(asked, isNewWay: isNewWay, from: location, missing: { router, _ in
      router.missingMaps(alongLatLons: latLons)
    }) { router, start in
      router.followTrack(latLons: latLons, from: start, type: type, approach: approach, fromStart: fromStart)
    }
    if startsAtOnce {
      startsWhenBuilt = phase == .building
    }
  }

  /// A route is being built, on the way too: its card is on the map.
  var isBuilding: Bool {
    phase == .building || coming != nil
  }

  /// The route followed stays with its panel meanwhile.
  var isBuildingOnTheWay: Bool {
    coming != nil
  }

  /// Of the finish of the route being built or planned.
  var askedName: String {
    (coming?.destination ?? destination)?.name ?? ""
  }

  /// Building a route that starts once built (a recovery, the phone's route): what was shown before stays.
  var isStartingAtOnce: Bool {
    phase == .building && startsWhenBuilt
  }

  /// Once, when the next navigation starts: the phone's route then goes from the map.
  var onNextStart: (() -> Void)?

  /// The phone's route taken over by the watch, followed from the watch or gone on with when the phone is lost: on
  /// forward from the user's point on it, or, far from it, by the approach to its start or to where it goes on
  /// (wearable::phone_route::GetHandOverLine; `metersLeft`: what the phone had left of it, when known). Started at
  /// once, recorded as a walk or a ride by its kind.
  func takeOver(phoneRoute line: WatchPolyline, name: String, type: WatchRouteType, metersLeft: Double?,
                from user: CLLocation?) {
    var rest = line
    if let user {
      let flat = line.latLons.flatMap { [NSNumber(value: $0.0), NSNumber(value: $0.1)] }
      let numbers = WatchWorkout.handOverLine(line: flat, metersLeft: metersLeft ?? -1, user: user.coordinate)
      rest = WatchPolyline(latLons: stride(from: 0, to: numbers.count - 1, by: 2).map {
        (numbers[$0].doubleValue, numbers[$0 + 1].doubleValue)
      })
    }
    follow(track: [rest], name: name, type: type, from: user, startsAtOnce: true, fromStart: true, isNamed: false,
           isUnderWay: metersLeft != nil)
  }

  /// Guidance along the trail with its heights, as the phone follows a selected one: from the point the
  /// user tapped on it (`entry`), in its direction or reversed; without an entry, from its end nearer to the
  /// user; far from that end but near one of its lines, from the nearest point unless `fromStart` (run G3).
  func follow(trail: WatchTrail, type: WatchRouteType, from location: CLLocation?,
              entry: CLLocationCoordinate2D? = nil, reverse: Bool = false, fromStart: Bool = false,
              isNewWay: Bool = true) {
    // The finish is known once the route is built.
    let destination = Destination(name: trail.name, coordinate: kCLLocationCoordinate2DInvalid, type: type)
    let retry = { [weak self] in
      guard let self else { return }
      follow(trail: trail, type: type, from: location, entry: entry, reverse: reverse, fromStart: fromStart,
             isNewWay: isNewWay)
    }
    let asked = Asked(destination: destination, startPoint: startPoint, isFollowingTrack: true,
                      trail: (trail, entry, reverse), followsFromStart: fromStart, retryBuild: retry)
    build(asked, isNewWay: isNewWay, from: location) { router, start in
      router.follow(trail: trail, from: start, entry: entry ?? kCLLocationCoordinate2DInvalid, reverse: reverse,
                    fromStart: fromStart, type: type)
    }
  }

  /// The trail or track is entered at its nearest point, its start being much farther (wearable::ChooseTrailEntry).
  @Published private(set) var entersAtNearest = false
  /// The trail or track was asked from its start: kept for another way of travel or the other way.
  private var followsFromStart = false
  /// The phone was on the way along the route taken over from it: its first point is where the user comes back to it.
  private var isUnderWay = false

  /// What the way left is on the approach: to the route's start, or back to a route under way.
  var toStartTitle: String {
    L(isUnderWay ? "watch_off_route" : "watch_to_start")
  }

  /// The trail or track entered at its start rather than at its nearest point.
  func followFromStart() {
    guard let destination, phase == .preview, entersAtNearest else { return }
    if let lastTrack {
      follow(track: lastTrack.parts, name: lastTrack.name, type: destination.type, from: planningStart,
             fromStart: true, isNewWay: false)
    } else if let lastTrail {
      follow(trail: lastTrail.trail, type: destination.type, from: planningStart, entry: lastTrail.entry,
             reverse: lastTrail.reverse, fromStart: true, isNewWay: false)
    }
  }

  /// The trail being followed, to build it the other way.
  private var lastTrail: (trail: WatchTrail, entry: CLLocationCoordinate2D?, reverse: Bool)?

  /// Whether the route is along a trail and can go the other way, as the phone's reverse button.
  var canReverse: Bool {
    phase == .preview && (lastTrail != nil || lastTrack != nil || loop != nil || pointsReversed != nil)
  }

  /// The track being followed, to follow it the other way.
  private var lastTrack: (parts: [WatchPolyline], name: String)?
  /// Not the phone's route taken over nor a recovered line: their name is not that of the way.
  private var isTrackNamed = false

  /// The name of the trail or the track followed, for the map; empty for another route.
  var routeName: String {
    lastTrail?.trail.name ?? (isTrackNamed ? lastTrack?.name : nil) ?? ""
  }

  func reverse() {
    guard let destination, phase == .preview else { return }
    // A round trip found goes round the other way: through its stops in reverse, though the roads end it a little off
    // its start.
    if let loop, lastTrack == nil, lastTrail == nil {
      build(to: destination, from: planningStart, stops: stops.reversed(), loop: loop)
      return
    }
    if let pointsReversed {
      plan(pointsReversed)
      return
    }
    if let lastTrack {
      follow(track: lastTrack.parts.reversed().map { WatchPolyline(latLons: $0.latLons.reversed()) },
             name: lastTrack.name, type: destination.type, from: planningStart, fromStart: followsFromStart,
             isNewWay: false)
      return
    }
    guard let lastTrail else { return }
    follow(trail: lastTrail.trail, type: destination.type, from: planningStart, entry: lastTrail.entry,
           reverse: !lastTrail.reverse, fromStart: followsFromStart, isNewWay: false)
  }

  /// The user looks at the map, not at a list over it.
  var isMapSeen = true
  /// Whether the map shows the route being built whole: a new one, or one changed in a list (a bookmark for its finish,
  /// its points): that may be far from what the map shows. One changed on the map (a point added, moved or taken out)
  /// leaves it as the user looks at it. Changed again while it is built, it is as it was to be. As showsWhole on Wear
  /// OS.
  private(set) var showsWhole = true
  /// The start, the stops and the finish of a route by the roads while it is built: the map shows them, the line comes
  /// there. A trail, a track and a recovered line are on the map already.
  @Published private(set) var plannedPoints = [CLLocationCoordinate2D]()

  /// `missing` tells the maps the route needs when it cannot be built without them.
  private func build(_ asked: Asked, isNewWay: Bool = false, from location: CLLocation?,
                     missing: (@Sendable (WatchRouter, CLLocationCoordinate2D) -> [String])? = nil,
                     _ body: @escaping @Sendable (WatchRouter, CLLocationCoordinate2D) -> WatchRouteResult) {
    guard let router else { return }
    guard let location else {
      if phase == .preview, let planned {
        restore(planned)
      }
      errorKey = "current_location_unknown_error_title"
      return
    }
    if phase == .navigating {
      putRouterAside()
      missingMaps = nil
      coming = asked
    } else {
      plan(asked, isNewWay: isNewWay)
    }
    let number = buildNumber
    let start = location.coordinate
    queue.async {
      let result = body(router, start)
      // Before the start, as the phone asks for the maps along a route: those it needs, or those a track leaves.
      let missingIds = switch result {
      case .success: router.missingMapsAlongRoute
      case .needMoreMaps: missing?(router, start) ?? []
      default: [String]()
      }
      let route = Route.kept(by: router)
      DispatchQueue.main.async {
        guard number == self.buildNumber, self.isBuilding else { return }
        self.didBuild(result, route: route, missing: missingIds)
      }
    }
  }

  private func plan(_ asked: Asked, isNewWay: Bool) {
    if isNewWay || phase == .idle || !isMapSeen {
      showsWhole = true
    } else if phase != .building {
      showsWhole = false
    }
    if planned == nil {
      dropRoute()
    } else {
      putAside()
    }
    waitingDestination = nil
    wantedEnd = nil
    take(asked)
    if asked.isFollowingTrack {
      plannedPoints = []
    }
    phase = .building
  }

  /// Trails of the map data around the point, the nearest first.
  func trails(near center: CLLocationCoordinate2D, radiusMeters: Double = Constants.trailsRadius) async -> [WatchTrail] {
    guard let router else { return [] }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.trails(near: center, radiusMeters: radiusMeters)) }
    }
  }

  /// Round trips as asked, the best first; `progress` on the router's queue.
  func loops(_ request: WatchLoopRequest, progress: @escaping (Double) -> Void) async -> [WatchLoop] {
    guard let router else { return [] }
    let maxCount = 3
    return await withCheckedContinuation { continuation in
      queue.async {
        continuation.resume(returning: router.loops(request, maxCount: maxCount, progress: progress))
      }
    }
  }

  func cancelLoops() {
    router?.cancel()
  }

  /// A leg of a route by points, by itself: the route kept stays; nil when stopped.
  func draftLeg(_ leg: WatchDraftLegToFind, type: WatchRouteType) async -> WatchDraftLeg? {
    guard let router else { return nil }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.draftLeg(from: leg.from, to: leg.to, type: type)) }
    }
  }

  func cancelDraftLeg() {
    router?.cancel()
  }

  /// Where "To here" of the trail leads; nil when it cannot be read.
  func point(of trail: WatchTrail, from start: CLLocationCoordinate2D) async -> WatchTrailPoint? {
    guard let router else { return nil }
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: router.point(of: trail, nearestTo: start)) }
    }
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

  /// What a recorded way went along: its surfaces and kinds of ways, matched to the roads by its stretches and scaled
  /// to the distance (run report W3).
  func composition(of track: WatchPolyline, stretchStarts: [Int]) async -> WatchRouteComposition? {
    guard let router else { return nil }
    let starts = stretchStarts.map { NSNumber(value: $0) }
    return await withCheckedContinuation { continuation in
      queue.async {
        continuation.resume(returning: router.composition(ofWay: track.coordinates, stretchStarts: starts))
      }
    }
  }

  /// The way done along the route, 0 on the approach: for its elevation chart and what lies ahead.
  var passedMeters: Double? {
    guard phase == .navigating, routeMeters > 0 else { return nil }
    return min(max(routeMeters - routeLeftMeters, 0), routeMeters)
  }

  /// The active energy so far: measured by the watch, otherwise estimated from the way done.
  var energyKcal: Double? {
    workout.metrics.energyKcal ?? samples.estimatedEnergyKcal(
      type: activity?.type ?? destination?.type ?? .pedestrian, profile: workout.profile
    )
  }

  /// The start, moved on by the time paused: the time since it is the moving time. On the approach the workout does
  /// not take in, its start.
  @Published private(set) var startTime: Date?

  /// The moving time shown at a moment: it stands still while paused and goes back only for a vehicle (the core's).
  func elapsedSeconds(at now: Date) -> Double {
    if let core {
      return core.snapshot(at: now).shownMovingSeconds
    }
    return activity.map { max(now.timeIntervalSince($0.start), 0) } ?? 0
  }

  /// Meters per second over the moving time, as the summary (the core's); nil in the first seconds or without one.
  func averageSpeed(at now: Date) -> Double? {
    core?.snapshot(at: now).averageSpeed?.doubleValue
  }

  // MARK: Auto-pause, laps, back at the start

  static let autoPauseKey = "WatchAutoPause"
  /// Laps are counted only when asked: a hiking tool, most walks need none.
  static let lapsKey = "WatchLaps"
  /// Laps counted in this workout: the Lap button shows.
  @Published private(set) var countsLaps = false
  @Published private(set) var isPaused = false
  /// Health's session paused by the app, by the core's settled pauses; the pause under way was held back from it.
  private var isHealthPaused = false
  /// The positions of a held fast stretch, for Health's route once it counts.
  private var heldRoute: [CLLocation] = []
  private var isHealthPauseHeld = false
  /// Why the workout stands, for the screens: the user's pause or its own (the auto-pause, a recovered workout before
  /// its question is answered); nil while it goes on.
  @Published private(set) var pause: WorkoutPause?
  /// Auto-paused by the GPS's silence while the motion says moving, not settled (wearable::WorkoutSession::
  /// IsPauseProvisional): the first seconds of a lost signal, told as such, not as a pause (S7).
  @Published private(set) var isPauseProvisional = false
  /// No position for a while (wearable::PositionQuality): the distances are the last ones known, and a stop may be
  /// the GPS's, not the user's (V-17).
  @Published private(set) var isPositionLost = false
  /// Moving and lost by the running workout's session, nil without one: the map's position mark shows it, so that
  /// the arrow and the dimmed dot never differ from "Waiting for GPS" (review 2 R3-9).
  @Published private(set) var workoutMark: WorkoutMark?
  /// The running workout's way of travel.
  private var coreType = WatchRouteType.pedestrian
  /// A lap just ended: shown a few seconds over the map, with a tap.
  @Published private(set) var lapNotice: WatchLap?
  private var lapNoticeTask: Task<Void, Never>?
  /// A free workout back at its start: the end is offered.
  @Published var isOfferingEndAtStart = false

  /// The running workout's inputs (wearable::activity_journal): left by a killed app, the workout to recover.
  static let journalURL = appSupportURL.appendingPathComponent("workout.journal")
  /// The route the workout follows, to take it again after a recovery.
  static let followedURL = appSupportURL.appendingPathComponent("workout.route")

  private static var appSupportURL: URL {
    let url = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
    try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
    return url
  }

  /// The core's session of a workout, from here on: auto-pause as set.
  private func startCore(type: WatchRouteType, kind: WatchWorkoutKind, isFree: Bool, name: String) {
    stopCore()
    isPaused = false
    isPositionLost = false
    lapNotice = nil
    isOfferingEndAtStart = false
    let autoPause = UserDefaults.standard.object(forKey: Self.autoPauseKey) as? Bool ?? true
    countsLaps = UserDefaults.standard.bool(forKey: Self.lapsKey)
    coreType = type
    let id = WorkoutRouteId(type: type, isFree: isFree, name: name)
    core = WatchWorkout(kind: kind, type: type, autoPause: autoPause,
                        isFree: isFree, lapMeters: countsLaps ? (MapModel.isImperial ? 1609.344 : 1000) : 0,
                        distanceFilterMeters: distanceFilterMeters, routeId: id.text,
                        journalPath: Self.journalURL.path)
    if let isMotionStill {
      core?.setMotion(still: NSNumber(value: isMotionStill))
    }
    startCoreTicker()
    refreshWorkout()
  }

  /// The start's access question answered (run report W7): a workout that counted no way yet begins now, not while the
  /// question was up, as on Wear OS.
  private func restartCoreIfUnmoved() {
    guard let core, !core.hasCountedWay, !core.waitsForRoute else { return }
    let id = WorkoutRouteId(text: core.routeId)
    startCore(type: coreType, kind: core.kind, isFree: core.isFree, name: id.name)
    startDate = self.core?.startDate ?? .now
  }

  /// The workout is over, saved or not: its journal goes (owner's choice 4: journals are not kept).
  private func stopCore() {
    coreTicker?.cancel()
    coreTicker = nil
    core = nil
    heldRoute = []
    isHealthPaused = false
    isHealthPauseHeld = false
    isPositionLost = false
    workoutMark = nil
    pause = nil
    wayLatLons = []
    marks = []
    onMarkPlaced = nil
    markNoticeTask?.cancel()
    readMarkNotices()
    samples = []
    lastSampleCount = -1
    traveledMeters = 0
    currentSpeed = nil
    currentAltitude = nil
    climbs = nil
    try? FileManager.default.removeItem(at: Self.journalURL)
  }

  /// At the next change without a position (a stop by the silence, the speed gone, the position lost), at least each
  /// half minute to keep the journal on the disk.
  private func startCoreTicker() {
    coreTicker?.cancel()
    coreTicker = Task { [weak self] in
      while !Task.isCancelled {
        // The core's delay: a little after the next change without a position, at most 30 s.
        try? await Task.sleep(for: .seconds(self?.core?.tickDelay ?? 30))
        guard !Task.isCancelled, let self, let core else { return }
        core.tick()
        refreshWorkout()
      }
    }
  }

  /// The motion coprocessor: still or moving, for a silent GPS to be a stop or lost; nil once its updates stop.
  func motionChanged(isStill: Bool?) {
    isMotionStill = isStill
    // The motion's access, which the altimeter needs too, may have come with it.
    updateAltimeter()
    guard let core else { return }
    core.setMotion(still: isStill.map { NSNumber(value: $0) })
    refreshWorkout()
  }

  /// The altimeter runs with the core's workout and the motion's access, which the app asks for with its note (the
  /// system would ask without it). Without the sensor (the simulators) the heights are the GPS's and the map's.
  private func updateAltimeter() {
    let wants = core != nil && CMAltimeter.isRelativeAltitudeAvailable()
      && CMAltimeter.authorizationStatus() == .authorized
    guard wants != isAltimeterRunning else { return }
    isAltimeterRunning = wants
    guard wants else {
      altimeter.stopRelativeAltitudeUpdates()
      return
    }
    altimeter.startRelativeAltitudeUpdates(to: .main) { [weak self] data, _ in
      // kPa.
      guard let self, let data else { return }
      core?.add(pressure: data.pressure.doubleValue * 1000)
    }
  }

  /// The power plan changed: on a rest no position comes to tell it.
  func powerPlanChanged(distanceFilter: Double, resting: Bool) {
    distanceFilterMeters = distanceFilter
    isGpsResting = resting
    guard let core else { return }
    core.setPowerPlan(distanceFilter: distanceFilter, resting: resting)
    refreshWorkout()
  }

  /// The core's events and live values after an input or a tick.
  private func refreshWorkout() {
    guard let core else { return }
    var isWithdrawn = false
    var resumedAt: Date?
    for event in core.takeEvents() {
      switch event.type {
      case .withdrawn:
        isWithdrawn = true
        // Health paused by it goes on from its start.
        resumedAt = event.date
      case .resumed:
        // A pause held back while provisional and settled only at its resume (a bus taken meanwhile): Health had none
        // of it, the summary has it (review 7 P2).
        if let since = event.settledSince, !isHealthPaused {
          workout.addPause(from: since, to: event.date)
        }
        // Dated as the core dates it, for Health's resume (a vehicle's end goes back to where the walk went on).
        resumedAt = event.date
      case .lap:
        if let lap = event.lap {
          tell(lap)
        }
      case .backAtStart:
        // A free workout, not a route: offered to end back at its start.
        if activity?.isRecording == true, phase == .idle {
          WristTaps.play(Tap.arrival)
          isOfferingEndAtStart = true
        }
      default:
        break
      }
    }
    let snapshot = core.snapshot(at: .now)
    if snapshot.state != .ended {
      // A withdrawn pause: no tap (no stop after all).
      changePaused(snapshot.state != .running, taps: !isWithdrawn)
      syncHealthPause(core, state: snapshot.state, resumedAt: resumedAt)
    }
    // While paused no position comes: the arrival counts the pause as it grows (each second with the screen on).
    if phase == .navigating, coming == nil, snapshot.state != .running, snapshot.state != .ended, let router {
      arrivalSeconds = router.arrivalSeconds(outing: core.outing)
      // The sunset against the arrival that grows with the pause, each minute as on the way.
      checkDaylight()
      showPendingDaylight()
    }
    let pause: WorkoutPause? = snapshot.state == .running || snapshot.state == .ended
      ? nil : core.pausedByUser ? .byUser : .byItself
    if pause != self.pause {
      self.pause = pause
    }
    isPositionLost = snapshot.positionLost
    let mark = snapshot.state == .ended
      ? nil : WorkoutMark(isMoving: snapshot.isMoving, isLost: snapshot.positionLost, isBicycle: coreType == .bicycle)
    if mark != workoutMark {
      workoutMark = mark
    }
    traveledMeters = snapshot.meters
    currentSpeed = snapshot.currentSpeed?.doubleValue
    currentAltitude = snapshot.altitude?.doubleValue
    climbs = snapshot.ascent.map { (Int($0.doubleValue.rounded()), Int((snapshot.descent?.doubleValue ?? 0).rounded())) }
    if !isPaused || startTime == nil {
      startTime = Date.now.addingTimeInterval(-snapshot.shownMovingSeconds)
    }
    if core.sampleCount != lastSampleCount {
      lastSampleCount = core.sampleCount
      samples = core.samples.map {
        WorkoutSample(time: $0.time, distance: $0.distance, altitude: $0.altitude?.doubleValue,
                      heartRate: $0.heartRate?.doubleValue)
      }
    }
    let marks = core.marks
    if marks.count != self.marks.count {
      self.marks = marks
      // One at a time: the next is dropped only once the last one is placed.
      if let last = marks.last {
        onMarkPlaced?(last.coordinate)
      }
      onMarkPlaced = nil
    }
    readMarkNotices()
    // A vehicle's stretch taken out of the way (run report W2): taken again whole.
    if core.trackCount < wayLatLons.count {
      wayLatLons = []
    }
    if core.trackCount > wayLatLons.count {
      wayLatLons += core.track(from: wayLatLons.count).map { ($0.coordinate.latitude, $0.coordinate.longitude) }
    }
  }

  /// The user pauses or resumes the workout: the core's pause by hand, journaled, so that a recovery keeps it; Health's
  /// session with it. The auto-pause never resumes it, the user's resume ends it; the guidance goes on meanwhile.
  func setPausedByUser(_ paused: Bool) {
    guard let core, recovered == nil else { return }
    core.setPaused(paused)
    refreshWorkout()
  }

  private func changePaused(_ paused: Bool, taps: Bool = true) {
    guard paused != isPaused else { return }
    isPaused = paused
    if taps {
      WristTaps.play(paused ? .stop : .start)
    }
  }

  /// Health's session follows the core's pauses once settled: a pause by the GPS's silence while the motion says moving
  /// may be withdrawn (no stop after all) and is held back until it is a stop, then dated at its start as the core
  /// dates it; withdrawn, Health never pauses (review 6 follow-up).
  private func syncHealthPause(_ core: WatchWorkout, state: WatchWorkoutState, resumedAt: Date?) {
    let isStanding = state != .running && state != .ended
    let isProvisional = isStanding && core.pauseProvisional
    if isProvisional != isPauseProvisional {
      isPauseProvisional = isProvisional
    }
    isHealthPauseHeld = isStanding && (isHealthPauseHeld || core.pauseProvisional)
    let paused = isStanding && !core.pauseProvisional
    guard paused != isHealthPaused else { return }
    isHealthPaused = paused
    // Dated as the core dates them, as the summary has them (review 9 P1-1: a vehicle's pause from its start).
    if paused {
      workout.pause(since: core.pauseStartDate)
    } else {
      workout.resume(since: resumedAt)
    }
  }

  /// A lap by hand, as the Workout app's double tap: ends here.
  func markLap() {
    guard activity != nil, countsLaps, let core else { return }
    _ = core.markLap()
    refreshWorkout()
  }

  private func tell(_ lap: WatchLap) {
    WristTaps.play(Tap.ahead)
    lapNotice = lap
    lapNoticeTask?.cancel()
    lapNoticeTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(6))
      guard !Task.isCancelled else { return }
      self?.lapNotice = nil
    }
  }

  /// Along the GPS positions, the same with Health or without it (owner's choice 2: the app's own distance on both
  /// watches; Health keeps its own figure inside Health).
  var traveledDistance: Double {
    traveledMeters
  }

  func start() {
    guard phase == .preview, let destination, destination.type.isNavigable, canLocate() else { return }
    countdown.run(kind: WatchWorkout.kind(for: destination.type), isOutingRunning: activity != nil) { [weak self] in
      self?.start(byUser: true)
    }
  }

  /// Not without the location access: its note tells how to give it.
  private func canLocate() -> Bool {
    guard [.denied, .restricted].contains(CLLocationManager().authorizationStatus) else { return true }
    AppModel.shared.map.tellLocationOffIfDenied()
    return false
  }

  /// The user cancelled the wait of Go, or left the planned route's screen: the next position does not start it.
  func cancelWaitingForPosition() {
    guard isWaitingForPosition else { return }
    isWaitingForPosition = false
    isWaitingAfterGo = false
    positionWaitTask?.cancel()
    AppModel.shared.map.isPositionAwaited = false
  }

  /// One the user asked for ends unstarted after a while, not to begin by itself long after; a route gone on with (a
  /// recovery, the phone's) waits on. As Wear's PositionWait (review 9 P1-5).
  private func waitForPosition(afterGo: Bool) {
    guard !isWaitingForPosition else { return }
    isWaitingForPosition = true
    isWaitingAfterGo = afterGo
    positionWaitStart = .now
    AppModel.shared.map.isPositionAwaited = true
    guard afterGo else { return }
    positionWaitTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(Constants.positionWaitSeconds))
      guard !Task.isCancelled else { return }
      self?.cancelWaitingForPosition()
      // Told: the plan is just there again otherwise.
      self?.errorKey = "unknown_current_position"
    }
  }

  /// A position came: whether the navigation still waits for it. The limit counts through the app's suspension and the
  /// watch's sleep, after which the position may come before the wait's task ends it.
  private var isStillWaitingForPosition: Bool {
    if isWaitingAfterGo, let positionWaitStart,
       positionWaitStart.duration(to: .now) >= .seconds(Constants.positionWaitSeconds) {
      cancelWaitingForPosition()
    }
    return isWaitingForPosition
  }

  /// `byUser`: Go; else a route that starts once built, or the position waited for.
  private func start(byUser: Bool) {
    guard phase == .preview, let destination, destination.type.isNavigable, canLocate() else { return }
    guard !isTakingWay else {
      startsWhenBuilt = true
      return
    }
    // Not from the last known position of long ago (the core's bound, run G5): the next position starts it, as on
    // Wear OS.
    guard WatchRouter.isPositionFreshForStart(-(lastLocation?.timestamp.timeIntervalSinceNow ?? 1)) else {
      waitForPosition(afterGo: byUser)
      return
    }
    if needsApproach {
      waitForPosition(afterGo: byUser)
      buildLateApproach()
      return
    }
    cancelWaitingForPosition()
    dropOtherWays()
    planned = nil
    // The guidance goes from the user: to a start chosen on the map by the approach.
    wasStartMarked = wasStartMarked || startPoint != nil
    nameMyPlaces()
    startPoint = nil
    phase = .navigating
    failedResume = nil
    onNextStart?()
    onNextStart = nil
    // The finish after the sunset, as planned: told at the start.
    toldLight = .day
    checkDaylight(force: true)
    // The maps a track leaves are not asked for on the way.
    dismissMissingMaps()
    isOnApproach = approach != nil
    // A route taken during a workout goes on with it. With an approach, the workout begins at the route's start
    // unless the user takes the approach in.
    if activity == nil {
      beginActivity(type: destination.type,
                    waitsForRoute: approach != nil && !includesApproachInWorkout)
    }
    keepFollowed()
    clearApproachPosition()
    // The first instruction right away, not at the next position.
    if let lastLocation {
      update(lastLocation)
    }
  }

  nonisolated static let chosenKindKey = "WatchChosenKind"

  /// What the Action button starts, as Wear OS's STEM button: the kind last chosen in the recording menu, a walk
  /// before any (wearable::workout_session::GetStartKind). Read by the intent off the main actor.
  nonisolated static var startKind: WatchWorkoutKind {
    WatchWorkout.startKind(lastChosen: UserDefaults.standard.object(forKey: chosenKindKey) as? Int ?? -1)
  }

  /// The kind chosen in the recording menu, for the Action button's next start.
  func rememberChosen(_ kind: WatchWorkoutKind) {
    UserDefaults.standard.set(kind.rawValue, forKey: Self.chosenKindKey)
  }

  /// A walk or a ride without a route, as the Workout app's: its start is kept to go back there.
  func startWorkout(kind: WatchWorkoutKind) {
    guard activity == nil else { return }
    cancel()
    beginActivity(type: kind == .ride ? .bicycle : .pedestrian, isFree: true)
  }

  private func beginActivity(type: WatchRouteType, waitsForRoute: Bool = false,
                             isFree: Bool = false) {
    // Also when another one began meanwhile: a route from the phone.
    defer { countdown.cancel() }
    startDate = .now
    let kind = WatchWorkout.kind(for: type)
    activity = Activity(start: startDate, type: type, kind: kind, isRecording: isFree,
                        waitsForRoute: waitsForRoute)
    // The Action button of Apple Watch Ultra marks a place during any workout of the app.
    RecordWorkoutIntent.offerMarkingPlaces()
    if waitsForRoute {
      stopCore()
      startTime = startDate
      // On the approach, not counted: the journal of the header alone keeps the outing through a kill (C7).
      let id = WorkoutRouteId(type: type, isFree: false, name: destination?.name ?? "")
      WatchWorkout.journalWaiting(kind: kind, type: type, routeId: id.text, journalPath: Self.journalURL.path)
    } else {
      startCore(type: type, kind: kind, isFree: isFree, name: destination?.name ?? "")
      addToCore(lastLocation)
    }
    // The measuring waits for the route's start.
    workout.start(for: kind, collecting: !waitsForRoute)
  }

  private func endActivity() {
    recoveredWithoutRoute = false
    resumingRoute = nil
    failedResume = nil
    isRetryingResume = false
    savePace(force: true)
    // Ended by the summary: where a pause began when ended while paused, as the summary.
    workout.stop(at: core?.endDate ?? .now)
    activity = nil
    stopCore()
    startTime = nil
    isPaused = false
    keptName = ""
    try? FileManager.default.removeItem(at: Self.followedURL)
  }

  // MARK: The cards: a mark, the way back

  /// Where Back leads by (WatchBackSetting), along the walked track unless chosen otherwise.
  static let backSettingKey = "WatchBackSetting"

  private var backSetting: WatchBackSetting {
    WatchBackSetting(rawValue: UserDefaults.standard.integer(forKey: Self.backSettingKey)) ?? .track
  }

  /// The controls of the outing under way (wearable::screen::GetCards).
  var cards: [WatchCardItem] {
    WatchLists.cards(of: core, backSetting: backSetting,
                     countsLaps: core == nil ? UserDefaults.standard.bool(forKey: Self.lapsKey) : countsLaps)
  }

  /// What Back offers now: nothing, one way, done at once, or the rows of one question.
  var backChoices: [WatchBackChoice] {
    core?.backChoices(for: backSetting) ?? []
  }

  /// Guidance back to the last mark or to where the outing began, started at once: along the walked track, or by the
  /// roads. The workout goes on, and ends at the start, not at a mark (WatchWorkout.endsAtArrival).
  func goBack(_ choice: WatchBackChoice) {
    guard let activity, let wayBack = core?.wayBack(for: choice) else { return }
    let name = choice.mark == 0 ? L("watch_start_point") : "\(L("watch_mark")) \(choice.mark)"
    let followed = phase == .navigating ? destination : nil
    let ownName = keptName.isEmpty ? core.map { WorkoutRouteId(text: $0.routeId).name } : keptName
    let outingName = followed.map { $0.outingName ?? $0.name } ?? ownName
    let target = Destination(name: name, coordinate: wayBack.target, type: activity.type, outingName: outingName ?? "",
                             backMark: choice.mark)
    if wayBack.line.isEmpty {
      build(to: target, from: lastLocation)
    } else {
      follow(wayBack: wayBack, to: target, from: lastLocation)
    }
    // Set after the build began: it drops the previous route with its flags. On the way it starts anyway.
    startsWhenBuilt = phase == .building
    // Its maps come later: from where the user is then, as on Wear OS.
    let retry: () -> Void = { [weak self] in self?.goBack(choice) }
    if coming == nil {
      retryBuild = retry
    } else {
      coming?.retryBuild = retry
    }
  }

  private func follow(wayBack: WatchWayBack, to target: Destination, from location: CLLocation?) {
    let retry = { [weak self] in
      guard let self else { return }
      follow(wayBack: wayBack, to: target, from: location)
      startsWhenBuilt = phase == .building
    }
    let asked = Asked(destination: target, startPoint: startPoint, isFollowingTrack: true, retryBuild: retry)
    build(asked, from: location) {
      $0.follow(wayBack: wayBack, from: $1, type: target.type)
    }
  }

  /// The breaks of the way back followed, meters along `route` in pairs: there the way is only the map's proposal. Set
  /// before the line they are of, which tells the map.
  private(set) var routeBreaks: [Double] = []
  /// The segments of `route` over the ground, off any way, by their first points: drawn dashed. Set before it too.
  private(set) var routeGround: [NSNumber] = []
  /// Those `route` is another way than, for its file.
  private var knownRoads = ""

  /// The outing's marks, a recovered one's too.
  @Published private(set) var marks: [WatchMark] = []
  /// The number of the mark just dropped, or of the one already at this spot, until the user was told of it (the core's
  /// rule: a few seconds once the screen has room for it).
  @Published private(set) var markNotice: Int?
  /// The number of the mark that waits for a position, dropped while the GPS is lost.
  @Published private(set) var waitingMark: Int?
  private var markNoticeTask: Task<Void, Never>?
  /// What the user sees told, and where.
  private var seenNotice: (screen: NoticeScreen, notice: WatchNotice) = (.map, .none)

  private var onMarkPlaced: ((CLLocationCoordinate2D) -> Void)?

  /// Marks the place on the outing, with a tap and a notice; whether it is a new one, not the last one's spot again. Nil
  /// while no outing counts. A new one is told to `onPlaced` with its position: now, or, dropped while the GPS is lost,
  /// at the next one.
  func dropMark(at coordinate: CLLocationCoordinate2D, onPlaced: @escaping (CLLocationCoordinate2D) -> Void) -> Bool? {
    var isNew: ObjCBool = false
    guard core?.dropMark(at: coordinate, isNew: &isNew) != nil else { return nil }
    if isNew.boolValue {
      onMarkPlaced = onPlaced
    }
    refreshWorkout()
    WristTaps.play(Tap.ahead)
    // The answer to the press comes before a lap's notice.
    lapNotice = nil
    countMarkNotice()
    return isNew.boolValue
  }

  /// What `screen` tells now, `none` for nothing; nil while the user does not see it. The core counts by it the time a
  /// mark was told.
  func onNotice(_ notice: WatchNotice?, on screen: NoticeScreen) {
    if let notice {
      seenNotice = (screen, notice)
    } else if seenNotice.screen == screen {
      seenNotice.notice = .none
    } else {
      // The other screen is seen by now, and has told its own.
      return
    }
    countMarkNotice()
  }

  private func countMarkNotice() {
    markNoticeTask?.cancel()
    let seconds = core?.onNotice(seenNotice.notice)?.doubleValue
    readMarkNotices()
    guard let seconds else { return }
    markNoticeTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(seconds))
      guard !Task.isCancelled else { return }
      self?.countMarkNotice()
    }
  }

  private func readMarkNotices() {
    let toTell = core?.markToTell?.intValue
    if toTell != markNotice {
      markNotice = toTell
    }
    let waiting = core?.waitingMark?.intValue
    if waiting != waitingMark {
      waitingMark = waiting
    }
  }

  /// Ends the navigation on the way with its summary, as the watch's Workout app ends a workout.
  func stop() {
    if activity != nil {
      WristTaps.play(.stop)
      arrival = summary(reached: false)
      endActivity()
    }
    dropRecoveredRoute()
    cancel()
  }

  /// The workout is over: the next position does not take its route up again.
  private func dropRecoveredRoute() {
    pendingRoute = nil
    recoveredLine = nil
    recoveredApproach = nil
    resumedAt = nil
    clearApproachPosition()
  }

  /// The last position on the approach the workout does not take in: its journal keeps none there, and a navigation
  /// killed on it is shown from here until the first fix (Wear OS run 2, P2-1). Each 10 s at most: some 15 m of a
  /// walk. As Wear's ApproachPosition.
  private func keepApproachPosition(_ location: CLLocation) {
    guard Date().timeIntervalSince(lastApproachPosition) >= 10 else { return }
    lastApproachPosition = Date()
    UserDefaults.standard.set([location.coordinate.latitude, location.coordinate.longitude],
                              forKey: Constants.approachPositionKey)
  }

  private var lastApproachPosition = Date.distantPast

  private var keptApproachPosition: CLLocationCoordinate2D? {
    guard let kept = UserDefaults.standard.array(forKey: Constants.approachPositionKey) as? [Double],
          kept.count == 2 else { return nil }
    return CLLocationCoordinate2D(latitude: kept[0], longitude: kept[1])
  }

  private func clearApproachPosition() {
    lastApproachPosition = .distantPast
    UserDefaults.standard.removeObject(forKey: Constants.approachPositionKey)
  }

  // MARK: Recovery after a kill

  /// Why a workout stands (`pause`).
  enum WorkoutPause {
    /// By the user (`setPausedByUser`): only the user's resume ends it.
    case byUser
    /// By itself: the auto-pause while the user stands, or a recovered workout before its question is answered.
    case byItself
  }

  /// A workout the killed app left: what it was, for the question.
  struct RecoveredWorkout: Equatable {
    var type: WatchRouteType
    var name: String
    /// A navigation, not a free recording, as the journal tells: for the question's wording (C0-3), as on Wear OS.
    var isNavigation: Bool
  }

  /// Where a recovered workout went on from: its journal's last position, for the map to follow from (C0-4).
  @Published private(set) var resumedAt: CLLocationCoordinate2D?

  /// The name of a workout's route no longer followed, for its summary: of a recovered one, or since a mark reached.
  private var keptName = ""

  /// At the launch: a workout the killed app left is asked about (owner's choice 5: always asked); one killed while
  /// it was saved is saved. Health's session the app left is taken back meanwhile, paused.
  func checkRecovery() {
    guard core == nil, activity == nil, FileManager.default.fileExists(atPath: Self.journalURL.path) else { return }
    guard let core = WatchWorkout.recover(journalPath: Self.journalURL.path) else {
      logger.warning("The journal of a workout is not readable")
      try? FileManager.default.removeItem(at: Self.journalURL)
      workout.endOrphanedSession()
      return
    }
    let id = WorkoutRouteId(text: core.routeId)
    coreType = id.type
    if core.waitsForRoute {
      // Killed on the approach (C7): still waiting for the route's start, nothing counted; its journal stays.
      keptName = id.name
      startDate = .now
      activity = Activity(start: startDate, type: id.type, kind: core.kind, isRecording: false, waitsForRoute: true)
      isPaused = false
      workout.recoverHealth(route: [])
      recovered = RecoveredWorkout(type: id.type, name: id.name, isNavigation: true)
      return
    }
    self.core = core
    keptName = id.name
    startDate = core.startDate
    activity = Activity(start: core.startDate, type: id.type, kind: core.kind, isRecording: core.isFree)
    // Told by the question, not by a tap.
    isPaused = core.state != .running
    refreshWorkout()
    workout.recoverHealth(route: core.track(from: 0))
    if core.state == .ended {
      saveRecovered()
    } else {
      recovered = RecoveredWorkout(type: id.type, name: id.name, isNavigation: core.isNavigation)
    }
  }

  /// The recovered workout goes on, with Health's session it had or a new one, and its route from where the
  /// user is.
  func continueRecovered() {
    guard let wasRecovered = recovered, let activity else { return }
    guard let core else {
      // Killed on the approach: led on to the route's start, the workout begins there.
      recovered = nil
      workout.continueRecovered(kind: activity.kind, collecting: false)
      pendingRoute = FollowedRoute.load(from: Self.followedURL).flatMap { $0.type.isNavigable ? $0 : nil }
      recoveredWithoutRoute = wasRecovered.isNavigation && pendingRoute == nil
      recoveredLine = pendingRoute?.line
      recoveredApproach = pendingRoute?.approach
      // Its journal has no position: the last one kept on the approach.
      resumedAt = keptApproachPosition
      if let pendingRoute, lastLocation != nil {
        resume(route: pendingRoute)
      }
      return
    }
    recovered = nil
    resumedAt = core.track(from: 0).last?.coordinate
    // As the workout began, from its journal, not as set now (review 2).
    countsLaps = core.lapMeters > 0
    // A pause the user made before the kill stays (the core keeps it); the relaunch's own ends.
    let wasPausedByUser = core.pausedByUser
    if !wasPausedByUser {
      core.setPaused(false)
    }
    workout.continueRecovered(kind: activity.kind, collecting: true)
    // Health's session as the core's state, from the next refresh: a user's pause stays one.
    isHealthPaused = false
    startCoreTicker()
    refreshWorkout()
    pendingRoute = FollowedRoute.load(from: Self.followedURL).flatMap { $0.type.isNavigable ? $0 : nil }
    // A navigation whose route file is gone goes on as a plain recording: the screens tell so.
    recoveredWithoutRoute = wasRecovered.isNavigation && pendingRoute == nil
    routeBreaks = pendingRoute?.breaks ?? []
    recoveredLine = pendingRoute?.line
    recoveredApproach = pendingRoute.flatMap { $0.isOnApproach == true ? $0.approach : nil }
    if let pendingRoute, lastLocation != nil {
      resume(route: pendingRoute)
    }
  }

  /// The system relaunched the app killed during a workout (WKApplicationDelegate.handleActiveWorkoutRecovery): Health's
  /// session is taken back only with the app's workout recovered from its journal, else ended unsaved (review 2 P1-4).
  func handleHealthRecovery() {
    if core == nil, activity == nil, FileManager.default.fileExists(atPath: Self.journalURL.path) {
      checkRecovery()
    }
    if let core, recovered != nil || activity != nil {
      workout.recoverHealth(route: core.track(from: 0))
    } else if activity?.waitsForRoute == true {
      // Killed on the approach: Health's session of the navigation, not collecting yet.
      workout.recoverHealth(route: [])
    } else {
      workout.endOrphanedSession()
    }
  }

  /// Saved as it was at the kill, with Health's session when there is one; after a reboot there is none and the
  /// workout is kept in the app only (owner's choice 3).
  func saveRecovered() {
    // Killed on the approach: nothing was counted to save.
    if core == nil, activity?.waitsForRoute == true {
      deleteRecovered()
      return
    }
    recovered = nil
    stop()
  }

  /// Not kept: nor its journal, its route or Health's session.
  func deleteRecovered() {
    recovered = nil
    recoveredWithoutRoute = false
    failedResume = nil
    dropRecoveredRoute()
    // Not the next free walk's name.
    keptName = ""
    workout.discard()
    activity = nil
    stopCore()
    startTime = nil
    isPaused = false
    try? FileManager.default.removeItem(at: Self.followedURL)
  }

  /// A route by the roads is built anew from the user through its stops left (C1); a trail or a track goes on forward
  /// from the journal's progress, with the stops not passed yet (review 2 P1-6), entered there with no approach to a
  /// start behind (C0-1).
  private func resume(route: FollowedRoute) {
    // Kept until the router and a position are there: the map loads after the launch (review 2 R3-10).
    guard router != nil, let lastLocation else { return }
    pendingRoute = nil
    resumingRoute = route
    let stopsLeft = (route.stops ?? []).map {
      Stop(name: $0.name, coordinate: CLLocationCoordinate2D(latitude: $0.latitude, longitude: $0.longitude))
    }
    guard let finish = route.line.latLons.last else { return }
    let line = route.line.latLons.flatMap { [NSNumber(value: $0.0), NSNumber(value: $0.1)] }
    // A way back with breaks: their ways are found anew, as they were (wearable::GetResumeWayBack).
    if let breaks = route.breaks, !breaks.isEmpty {
      let wayBack = WatchWayBack(resuming: line, breaks: breaks.map { NSNumber(value: $0) },
                                 passedMeters: core?.passedMeters?.doubleValue ?? 0, user: lastLocation.coordinate)
      if !wayBack.line.isEmpty {
        follow(wayBack: wayBack, to: Destination(name: route.name, coordinate: wayBack.target, type: route.type,
                                                 outingName: route.outingName, backMark: route.backMark),
               from: lastLocation)
        startsWhenBuilt = phase == .building
        return
      }
    }
    // The core's decision (wearable::GetResumeCourse), with the stops not passed yet (review 2 P1-6). A file from before
    // it was kept does not tell of the approach: then only a workout that waits for the start does.
    let isOnApproach = route.isOnApproach == true || activity?.waitsForRoute == true
    let course = WatchWorkout.resumeCourse(line: line,
                                           byRoads: route.isRoads, isOnApproach: isOnApproach,
                                           passedMeters: core?.passedMeters?.doubleValue ?? 0,
                                           user: lastLocation.coordinate)
    if course.byRoads {
      if CLLocationCoordinate2DIsValid(course.start) {
        startPoint = Stop(name: "", coordinate: course.start)
      }
      build(to: Destination(name: route.name, coordinate: CLLocationCoordinate2D(latitude: finish.0, longitude: finish.1),
                            type: route.type, outingName: route.outingName, backMark: route.backMark),
            from: planningStart, stops: stopsLeft, knownRoads: route.knownRoads)
    } else {
      let line = WatchPolyline(latLons: stride(from: 0, to: course.line.count - 1, by: 2).map {
        (course.line[$0].doubleValue, course.line[$0 + 1].doubleValue)
      })
      // Its line begins where the user chose to enter it: never entered anew at its nearest point (review 9 P1-4).
      follow(track: [line], name: route.name, type: route.type, from: lastLocation, approach: course.hasApproach,
             fromStart: true, outingName: route.outingName, backMark: route.backMark, isNamed: false,
             isUnderWay: route.isUnderWay == true)
      if phase == .building {
        stops = stopsLeft
      }
    }
    startsWhenBuilt = phase == .building
  }

  /// The line followed now, its length and its stops left, for a recovered navigation; a new line's progress starts
  /// at 0.
  private func keepFollowed(resetsProgress: Bool = true) {
    guard phase == .navigating, let route, let destination else { return }
    let stops = stops.map {
      FollowedRoute.Stop(name: $0.name, latitude: $0.coordinate.latitude, longitude: $0.coordinate.longitude)
    }
    FollowedRoute(type: destination.type, name: destination.name, line: route, stops: stops,
                  isRoads: !isFollowingTrack, entersAtNearest: entersAtNearest, approach: approach,
                  breaks: routeBreaks.isEmpty ? nil : routeBreaks, outingName: destination.outingName,
                  backMark: destination.backMark, isStartMarked: wasStartMarked, knownRoads: knownRoads,
                  isOnApproach: isOnApproach, isUnderWay: isUnderWay)
      .save(to: Self.followedURL)
    guard resetsProgress else { return }
    followedLength = zip(route.latLons, route.latLons.dropFirst()).reduce(0) {
      $0 + CLLocation(latitude: $1.0.0, longitude: $1.0.1).distance(from: CLLocation(latitude: $1.1.0, longitude: $1.1.1))
    }
    core?.setProgress(0)
  }

  /// Asked before the navigation stops, as the Workout app's "End Workout Confirmation".
  static let stopConfirmationKey = "WatchStopConfirmation"

  private func summary(reached: Bool) -> WorkoutSummary {
    let metrics = workout.metrics
    // Ended here: a kill after it saves the workout at the next launch.
    core?.end()
    refreshWorkout()
    let samples = samples
    let heartRates = samples.compactMap(\.heartRate)
    // The heights recorded on the way; without them the route's, without what is left of it on the way.
    let ascent = core?.ascent.map { Int($0.doubleValue.rounded()) } ?? elevation.map {
      reached ? $0.ascent : max($0.ascent - (details?.remainingAscent ?? 0), 0)
    }
    let summary = WorkoutSummary(id: workout.workoutId, reached: reached,
                                 name: destination.map { $0.outingName ?? $0.name } ?? keptName,
                                 routeType: (activity?.type ?? destination?.type ?? .pedestrian).rawValue,
                                 start: core?.startDate ?? startDate, end: core?.endDate ?? .now,
                                 // Owner's choice 2: the app's own distance, as shown on the way; what was walked, as
                                 // its splits add up to, not the route's length (watchos F10).
                                 distanceMeters: traveledMeters,
                                 ascentMeters: ascent, descentMeters: core?.descent.map { Int($0.doubleValue.rounded()) },
                                 steps: metrics.steps,
                                 energyKcal: metrics.energyKcal ?? samples.estimatedEnergyKcal(
                                   type: activity?.type ?? destination?.type ?? .pedestrian,
                                   profile: workout.profile
                                 ),
                                 averageHeartRate: metrics.averageHeartRate ?? core?.averageHeartRate?.doubleValue
                                   ?? (heartRates.isEmpty ? nil : heartRates.reduce(0, +) / Double(heartRates.count)),
                                 maxHeartRate: metrics.maxHeartRate ?? core?.maxHeartRate?.doubleValue ?? heartRates.max(),
                                 samples: samples, track: WatchPolyline(latLons: wayLatLons),
                                 stretchStarts: core?.stretchStarts.map(\.intValue),
                                 pausedSeconds: core?.pausedSeconds,
                                 laps: handLaps,
                                 isRecording: activity?.isRecording)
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
  /// Those of it told as they came near; the stops and the finish have their own notices.
  private var aheadPlaces: [WatchAheadPoint] = []
  private var toldAheadCount = 0
  private var nearAheadTask: Task<Void, Never>?

  private func findAhead() {
    guard let router else { return }
    let marks = aheadMarks
    let stops = stops.map { CLLocation(latitude: $0.coordinate.latitude, longitude: $0.coordinate.longitude) }
    queue.async {
      let points = router.ahead(markLatLons: marks.latLons, markNames: marks.names, stops: stops)
      DispatchQueue.main.async {
        self.ahead = points
        self.aheadPlaces = points.filter { $0.kind != .stop && $0.kind != .finish }
        self.toldAheadCount = 0
      }
    }
  }

  /// A place ahead that is near by the core's choice: a tap and its name; each once. It waits, not told yet, until its
  /// card can be seen; passed meanwhile, it is left out.
  private func tellNearAhead(isTapped: Bool) {
    guard mayTellPassing(isTapped: isTapped), let passed = passedMeters,
          let near = WatchRouter.nearPlace(of: aheadPlaces.map { NSNumber(value: $0.routeMeters) },
                                           first: toldAheadCount, passed: passed)?.intValue else { return }
    toldAheadCount = near + 1
    if Self.turnHaptics {
      WristTaps.play(Tap.ahead)
    }
    nearAhead = aheadPlaces[near]
    nearAheadTask?.cancel()
    nearAheadTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(6))
      guard !Task.isCancelled else { return }
      self?.nearAhead = nil
    }
  }

  /// A place ahead or the sunset may be told, by the core's rule; `isTapped`: this position had a tap of its own.
  private func mayTellPassing(isTapped: Bool) -> Bool {
    guard let details else { return false }
    let isNoticeShown = isRouteStarted || reached != nil || lapNotice != nil || markNotice != nil
      || daylightNotice != nil || nearAhead != nil
    return WatchPosition.mayTellPassing(metersToTurn: details.distanceToTurn?.meters ?? -1,
                                        bicycle: coreType == .bicycle, isTurnPanelDue: isTurnPanelDue,
                                        isTapped: isTapped,
                                        isNoticeShown: isNoticeShown,
                                        isRouteLost: isRerouting || isWrongWay || details.distanceToRoute != nil)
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

  /// Weighs the arrival with the rests, the approach included, against the sunset at the finish: when a route is kept
  /// and each minute on the way. On the way a worse one is told once (our choice: a tap and 8 s over the map, as a
  /// place ahead).
  private func checkDaylight(force: Bool = false) {
    guard force || Date().timeIntervalSince(lastDaylightCheck) >= 60 else { return }
    lastDaylightCheck = Date()
    guard let finish = route?.latLons.last, destination?.type != .ruler else {
      daylightWarning = nil
      return
    }
    let coordinate = CLLocationCoordinate2D(latitude: finish.0, longitude: finish.1)
    let now = Self.now
    let light = WatchDaylight.arrivalLight(at: coordinate, arrival: now.addingTimeInterval(arrivalSeconds), now: now)
    let warning = light == .day ? nil
      : DaylightWarning(light: light, sunset: WatchDaylight.sunset(at: coordinate, now: now))
    daylightWarning = warning
    guard phase == .navigating, let warning, warning.light.rawValue > toldLight.rawValue else { return }
    toldLight = warning.light
    daylightPending = warning
  }

  /// A worse light to tell, until it can be seen (run G6): as on Wear OS, its 8 s and its tap begin only when no other
  /// notice and no close turn hides it.
  private var daylightPending: DaylightWarning?

  private func showPendingDaylight(isTapped: Bool = false) {
    guard let warning = daylightPending, mayTellPassing(isTapped: isTapped) else { return }
    daylightPending = nil
    if Self.turnHaptics {
      WristTaps.play(Tap.ahead)
    }
    daylightNotice = warning
    daylightNoticeTask?.cancel()
    daylightNoticeTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(8))
      guard !Task.isCancelled else { return }
      self?.daylightNotice = nil
    }
  }

  /// The arrival shown, in seconds from now: the watch's own with the rests while it guides, else the phone's while its
  /// route is shown (now + the time left it sent), else none. As shownArrivalSeconds on Wear OS.
  func shownArrivalSeconds(phone: WatchNavigationDetails?) -> Double? {
    details != nil ? arrivalSeconds : phone?.remainingTimeSeconds.map(Double.init)
  }

  /// " +1" after an arrival's time when it is after today on the watch's clock (wearable::daylight::GetDaysAfter), as
  /// arrivalDayMark on Wear OS; empty today.
  static func arrivalDayMark(arrival: Date, now: Date) -> String {
    let days = WatchDaylight.daysAfterToday(arrival: arrival, now: now)
    return WatchSidePanel.text(signed: days > 0 ? " +\(days)" : "")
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

  /// The way to a place ahead from the position, with the approach while on it: meters, seconds at the user's pace on
  /// the way's grades with the rests, and the route's climbing.
  func way(to point: WatchAheadPoint) -> (meters: Double, seconds: Double, ascent: Double)? {
    guard let passed = passedMeters, coming == nil, let router else { return nil }
    let ascent = elevation.map {
      WatchRouter.ascent(distances: $0.distances, cumAscents: $0.cumAscents, from: passed, to: point.routeMeters)
    } ?? 0
    let way = router.way(to: point.routeMeters)
    return (way.meters, way.seconds, ascent)
  }

  /// The workout's samples so far, for its live charts.
  @Published private(set) var samples: [WorkoutSample] = []

  /// Live values of the workout for its metric pages, from the samples as they come.
  private(set) var currentSpeed: Double?
  private(set) var currentAltitude: Double?
  private(set) var climbs: (ascent: Int, descent: Int)?

  /// The running workout's kind, for its pages; without one a walk, as on Wear OS (`Workout.kind`).
  var workoutKind: WatchWorkoutKind {
    activity?.kind ?? .walk
  }

  /// The laps marked by hand, for the summary.
  private var handLaps: [WorkoutLap]? {
    let laps = core?.handLaps.map { WorkoutLap(meters: $0.meters, seconds: $0.seconds) } ?? []
    return laps.isEmpty ? nil : laps
  }

  /// A position for the core's session: the GPS's height when it measures it well, otherwise the route's
  /// elevation chart's at the position (the core chooses); while the barometer measures, the terrain's under it too.
  /// The progress and those heights are its own, not of the `earlier` ones: they are for the way only.
  private func addToCore(_ location: CLLocation?, earlier: [CLLocation] = []) {
    guard let location, let core else { return }
    core.setPowerPlan(distanceFilter: distanceFilterMeters, resting: isGpsResting)
    for position in earlier {
      keep(position, in: core, demAltitude: .nan, isEarlier: true)
    }
    if phase == .navigating, let followedLength {
      core.setProgress(max(followedLength - routeLeftMeters, 0))
    }
    keep(location, in: core, demAltitude: passedMeters.flatMap { routeAltitude(at: $0) } ?? .nan, isEarlier: false)
    if core.wantsTerrain {
      readTerrain(for: location.coordinate)
    }
    refreshWorkout()
  }

  private func keep(_ location: CLLocation, in core: WatchWorkout, demAltitude: Double, isEarlier: Bool) {
    let kept = core.trackCount
    core.add(location, demAltitude: demAltitude, isEarlier: isEarlier)
    // A position kept for the way: the route saved with the workout too, once its stretch is known to count (review 9
    // P1-1: a vehicle's positions stay out of Health's route).
    if core.trackCount > kept {
      heldRoute.append(location)
    }
    if core.trackCount < kept {
      heldRoute.removeAll()
    } else if !core.holdsWay {
      heldRoute.forEach(workout.addRoute)
      heldRoute.removeAll()
    }
  }

  /// The terrain's height under the position just added, for the barometer's offset: read on the queue as the router
  /// reads the maps, told for that position (the core takes it only while it is the last one).
  private func readTerrain(for coordinate: CLLocationCoordinate2D) {
    guard let router else { return }
    queue.async { [weak self] in
      guard let height = router.elevation(at: coordinate)?.doubleValue else { return }
      Task { @MainActor in
        self?.core?.addTerrain(height, latitude: coordinate.latitude, longitude: coordinate.longitude)
      }
    }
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
    onNextStart = nil
    if phase == .idle, let waitingDestination {
      pointsLeft = WatchRoutePoints(start: routePoints.start, stops: routePoints.stops,
                                    finish: WatchRoutePoint(name: waitingDestination.name,
                                                            coordinate: waitingDestination.coordinate))
    }
    savePace(force: true)
    // The navigation is over: no route to take again after a kill. Not at the start of a build, which may be the
    // rebuild of a recovered one (review 2 R3-10: a second kill then lost it).
    try? FileManager.default.removeItem(at: Self.followedURL)
    dropRoute()
    plannedPoints = []
    dismissMissingMaps()
    wasStartMarked = false
    startPoint = nil
    waitingDestination = nil
    wantedEnd = nil
  }

  /// The cross of a route being built: the one planned or followed before it is the way again; without one, none.
  func cancelBuilding() {
    guard coming != nil || planned != nil else {
      cancel()
      return
    }
    buildNumber += 1
    router?.cancel()
    onNextStart = nil
    if coming != nil {
      goOnAsBefore()
    } else if let planned {
      returnTo(planned)
    }
  }

  /// Another is built in place of the route planned, which stays on the map till then.
  private func putAside() {
    routeNumber += 1
    cancelWaitingForPosition()
    startsWhenBuilt = false
    putRouterAside()
    replacedPoints = planned.map { ($0.stops, $0.startPoint) }
  }

  private func putRouterAside() {
    dropOtherWays()
    buildNumber += 1
    router?.cancel()
    let router = router
    queue.async { router?.putRouteAside() }
  }

  /// The route asked for on the way did not come: the guidance goes on along the one followed, from the last position.
  private func goOnAsBefore() {
    coming = nil
    let router = router
    queue.async { router?.takeRouteBack() }
    if let waitingLocation {
      self.waitingLocation = nil
      guide(by: waitingLocation)
    }
  }

  private func returnTo(_ planned: Asked) {
    let router = router
    queue.async { router?.takeRouteBack() }
    startsWhenBuilt = false
    restore(planned)
    replacedPoints = nil
    phase = .preview
  }

  private func restore(_ planned: Asked) {
    take(planned)
    UserDefaults.standard.set(planned.destination.type.rawValue, forKey: Constants.routeTypeKey)
  }

  private func take(_ asked: Asked) {
    wasStartMarked = resumingRoute?.isStartMarked == true
    destination = asked.destination
    stops = asked.stops
    startPoint = asked.startPoint
    loop = asked.loop
    isFollowingTrack = asked.isFollowingTrack
    lastTrail = asked.trail
    lastTrack = asked.track
    isTrackNamed = asked.isTrackNamed
    followsFromStart = asked.followsFromStart
    isUnderWay = asked.isUnderWay
    missingMaps = asked.missingMaps
    retryBuild = asked.retryBuild
    needsApproach = asked.needsApproach
    if !asked.isFollowingTrack {
      UserDefaults.standard.set(asked.destination.type.rawValue, forKey: Constants.routeTypeKey)
    }
  }

  /// `isBuilt`: the router has the next one already.
  private func dropRoute(isBuilt: Bool = false) {
    routeNumber += 1
    dropOtherWays()
    mayHaveOtherWays = false
    planned = nil
    coming = nil
    replacedPoints = nil
    loop = nil
    isFollowingTrack = false
    voice.reset()
    daylightWarning = nil
    daylightNotice = nil
    daylightPending = nil
    cancelWaitingForPosition()
    toldLight = .day
    arrivalSeconds = 0
    entersAtNearest = false
    ahead = []
    aheadPlaces = []
    nearAhead = nil
    startsWhenBuilt = false
    if !isBuilt {
      buildNumber += 1
      router?.cancel()
      let router = router
      queue.async { router?.clearRoute() }
    }
    phase = .idle
    destination = nil
    route = nil
    // A recovered line stays on the map until its route is built.
    if recoveredLine == nil {
      routeBreaks = []
    }
    routeGround = []
    knownRoads = ""
    elevation = nil
    composition = nil
    details = nil
    isRerouting = false
    isWrongWay = false
    isTurnPanelDue = false
    metersToRoute = nil
    waitingLocation = nil
    rejoinCourse = nil
    routeSnap = nil
    approach = nil
    approachDistanceMeters = 0
    approachTimeSeconds = 0
    isOnApproach = false
    routeStartedTask?.cancel()
    isRouteStarted = false
    reachedTask?.cancel()
    reached = nil
    rebuildPolicy.reset()
    couldNotRebuild = false
    missedStop.reset()
    askedStop = nil
    leaving = []
    stops = []
  }

  /// The user asks to try again after `couldNotRebuild`: at the next position off the route, from the first pause.
  func retryRebuild() {
    rebuildPolicy.retry()
    couldNotRebuild = false
  }

  /// The newest position; the `earlier` ones that came together with it are for the recording only.
  func update(_ location: CLLocation, earlier: [CLLocation] = []) {
    // Not on the approach that the workout does not take in.
    let measures = activity != nil && activity?.waitsForRoute != true
    lastLocation = location
    if isStillWaitingForPosition {
      start(byUser: false)
    }
    buildLateApproach()
    if phase == .idle, router != nil, waitingTrailTask == nil {
      buildWaiting()
    }
    if phase == .navigating, activity?.waitsForRoute == true {
      keepApproachPosition(location)
    }
    if let pendingRoute {
      resume(route: pendingRoute)
    } else if let failedResume, activity != nil, phase == .idle, router != nil,
              rebuildPolicy.action(at: location.coordinate, offRoute: true, hasMap: true) == .build {
      self.failedResume = nil
      isRetryingResume = true
      resume(route: failedResume)
    }
    if measures {
      addToCore(location, earlier: earlier)
    }
    guard phase == .navigating else { return }
    guide(by: location)
  }

  /// The guidance at a position, one at a time on the router's queue. A position that comes meanwhile waits, the newest
  /// only, and is guided by next: standing still no later one comes, and the last place, the pin reached, must not be
  /// lost (watchos F15).
  private func guide(by location: CLLocation) {
    guard let router else { return }
    // On the router's queue, busy with the build, the route followed put aside.
    guard !isUpdating, coming == nil else {
      // Not for the moment a position is matched in.
      if coming != nil || waitingLocation != nil {
        routeSnap?.isHeld = true
      }
      waitingLocation = location
      return
    }
    isUpdating = true
    let followsTrack = isFollowingTrack
    // The rests so far, as the workout's journal has them, for the arrival.
    let outing = core?.outing
    queue.async {
      router.followsTrack = followsTrack
      router.setOuting(outing)
      let state = router.update(with: location)
      DispatchQueue.main.async {
        self.isUpdating = false
        if self.phase == .navigating, let state {
          self.didUpdate(state, location: location)
        }
        if let next = self.waitingLocation {
          self.waitingLocation = nil
          if self.phase == .navigating {
            self.guide(by: next)
          }
        }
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
    /// The route's and the approach's time with the user's rests.
    var arrival = 0.0
    var entersAtNearest = false
    /// Of a way back.
    var breaks: [Double] = []
    var ground: [NSNumber] = []
    /// `WatchRouter.knownRoads`.
    var knownRoads = ""
    var mayHaveOtherWays = false

    /// What the router keeps, on its queue.
    static func kept(by router: WatchRouter) -> Route {
      Route(latLons: router.routeLatLons, distance: router.routeDistanceMeters,
            time: router.routeTimeSeconds, elevation: router.routeElevation,
            composition: router.routeComposition, approachLatLons: router.approachLatLons,
            approachDistance: router.approachDistanceMeters, approachTime: router.approachTimeSeconds,
            arrival: router.plannedArrivalSeconds, entersAtNearest: router.entersAtNearest,
            breaks: router.wayBackBreaks.map(\.doubleValue), ground: router.groundSegments,
            knownRoads: router.knownRoads,
            mayHaveOtherWays: router.mayHaveOtherWays)
    }
  }

  /// The line and the numbers of the route the router keeps.
  private func show(_ route: Route, along latLons: Data) {
    let polyline = WatchPolyline(coordinates: latLons)
    if let last = polyline.latLons.last {
      destination?.asked = destination?.asked ?? destination?.coordinate
      destination?.coordinate = CLLocationCoordinate2D(latitude: last.0, longitude: last.1)
    }
    routeBreaks = route.breaks
    routeGround = route.ground
    knownRoads = route.knownRoads
    self.route = polyline
    // Its route drawn instead from here.
    recoveredLine = nil
    recoveredApproach = nil
    findAhead()
    distanceMeters = route.distance
    timeSeconds = route.time
    routeLeftMeters = route.distance
    routeMeters = route.distance
    elevation = route.elevation
    composition = route.composition
    approach = route.approachLatLons.map { WatchPolyline(coordinates: $0) }
    approachDistanceMeters = route.approachDistance
    approachTimeSeconds = route.approachTime
    arrivalSeconds = route.arrival
    mayHaveOtherWays = route.mayHaveOtherWays && loop == nil
    checkDaylight(force: true)
  }

  /// Those of the route planned; never while it is followed.
  @Published private(set) var otherWays = OtherWays()
  /// By the roads, and not a round trip, which has those found with it.
  @Published private(set) var mayHaveOtherWays = false
  /// Of the search going on: it ends before the next one starts too.
  private var stopsOtherWays: OSAllocatedUnfairLock<Bool>?
  /// The router has another way already, the rest here not yet.
  private var isTakingWay = false
  private var noOtherWaysTask: Task<Void, Never>?

  /// Asked for: they come one after another, or it is told for a moment that there are none.
  func findOtherWays() {
    guard phase == .preview, mayHaveOtherWays, !otherWays.isSearching, otherWays.found.isEmpty else { return }
    guard !otherWays.isSearched else {
      tellNoOtherWays()
      return
    }
    findNextOtherWay()
  }

  private func findNextOtherWay() {
    guard let router else { return }
    let stops = OSAllocatedUnfairLock(initialState: false)
    stopsOtherWays = stops
    otherWays.isSearching = true
    queue.async {
      guard !stops.withLock({ $0 }) else { return }
      let isFound = router.findOtherWay()
      let ways = router.otherWays
      DispatchQueue.main.async {
        guard !stops.withLock({ $0 }) else { return }
        guard !isFound else {
          self.otherWays.found = ways
          ways.last.map { AccessibilityNotification.Announcement($0.spoken).post() }
          self.findNextOtherWay()
          return
        }
        self.stopsOtherWays = nil
        self.otherWays.isSearching = false
        self.otherWays.isSearched = true
        if ways.isEmpty {
          self.tellNoOtherWays()
        }
      }
    }
  }

  private func tellNoOtherWays() {
    otherWays.tellsNone = true
    AccessibilityNotification.Announcement(L("watch_other_ways_none")).post()
    noOtherWaysTask?.cancel()
    noOtherWaysTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(4))
      guard !Task.isCancelled else { return }
      self?.otherWays.tellsNone = false
    }
  }

  private func stopOtherWays() {
    guard let stopsOtherWays else { return }
    stopsOtherWays.withLock { $0 = true }
    self.stopsOtherWays = nil
    router?.cancel()
  }

  /// The route changes, starts or goes: the search ends and the ways found go.
  func dropOtherWays() {
    guard otherWays != OtherWays() else { return }
    stopOtherWays()
    noOtherWaysTask?.cancel()
    otherWays = OtherWays()
    let router = router
    queue.async { router?.clearOtherWays() }
  }

  /// It becomes the route and the route takes its place; the search for one more goes on.
  func chooseOtherWay(_ index: Int) {
    guard phase == .preview, !isTakingWay, otherWays.found.indices.contains(index), let router else { return }
    let wasSearching = otherWays.isSearching
    stopOtherWays()
    isTakingWay = true
    // The map stays as it is: they are all on it.
    showsWhole = false
    let number = routeNumber
    queue.async {
      router.chooseOtherWay(index)
      let route = Route.kept(by: router)
      let missing = router.missingMapsAlongRoute
      let ways = router.otherWays
      DispatchQueue.main.async {
        self.isTakingWay = false
        guard number == self.routeNumber, self.phase == .preview, let latLons = route.latLons else { return }
        self.show(route, along: latLons)
        self.missingMaps = missing.isEmpty ? nil : MissingMaps(ids: missing, blocksRoute: false)
        self.planned?.missingMaps = self.missingMaps
        self.otherWays.found = ways
        if self.startsWhenBuilt {
          self.startsWhenBuilt = false
          self.start(byUser: false)
        } else if wasSearching {
          self.findNextOtherWay()
        }
      }
    }
  }

  private func didBuild(_ result: WatchRouteResult, route: Route, missing: [String]) {
    defer { plannedPoints = [] }
    let resumed = resumingRoute
    resumingRoute = nil
    if isRetryingResume {
      isRetryingResume = false
      rebuildPolicy.didBuild(result == .success)
    }
    guard result == .success, let latLons = route.latLons else {
      if let resumed, activity != nil, result != .cancelled {
        failedResume = resumed
      }
      let retry = coming?.retryBuild ?? retryBuild
      if coming != nil {
        goOnAsBefore()
      } else if let planned {
        returnTo(planned)
      } else {
        phase = .idle
        destination = nil
        // Its letters stayed on the map without a route.
        stops = []
        startsWhenBuilt = false
      }
      if result == .needMoreMaps, !missing.isEmpty {
        missingMaps = MissingMaps(ids: missing, blocksRoute: true)
        retryBuild = retry
      } else if result != .cancelled {
        errorKey = Self.errorKey(result)
        logger.warning("No route: \(result.rawValue)")
      }
      return
    }
    if let coming {
      dropRoute(isBuilt: true)
      take(coming)
      startsWhenBuilt = true
      showsWhole = false
    }
    missingMaps = missing.isEmpty ? nil : MissingMaps(ids: missing, blocksRoute: false)
    show(route, along: latLons)
    entersAtNearest = route.entersAtNearest || resumed?.entersAtNearest == true
    phase = .preview
    if let destination {
      planned = Asked(destination: destination, stops: stops, startPoint: startPoint, loop: loop,
                      isFollowingTrack: isFollowingTrack, trail: lastTrail, track: lastTrack,
                      isTrackNamed: isTrackNamed, followsFromStart: followsFromStart, isUnderWay: isUnderWay,
                      missingMaps: missingMaps, retryBuild: retryBuild, needsApproach: needsApproach)
      replacedPoints = nil
      let router = router
      queue.async { router?.dropRouteAside() }
    }
    if startsWhenBuilt {
      startsWhenBuilt = false
      start(byUser: false)
    } else {
      // The position came while the route was built.
      buildLateApproach()
    }
  }

  private var needsApproach = false
  private var isBuildingLateApproach = false

  /// The planned route begins at a start chosen while the position was not known: with the first one the way there, as
  /// it would have been built with the route, which stays. The guidance waits for it.
  private func buildLateApproach() {
    guard phase == .preview, needsApproach, !isBuildingLateApproach, let router, let user = lastLocation?.coordinate
    else { return }
    isBuildingLateApproach = true
    let number = routeNumber
    queue.async {
      let result = router.buildApproach(from: user)
      let latLons = router.approachLatLons
      let (meters, seconds) = (router.approachDistanceMeters, router.approachTimeSeconds)
      let arrival = router.plannedArrivalSeconds
      DispatchQueue.main.async {
        self.isBuildingLateApproach = false
        guard number == self.routeNumber, self.phase == .preview, result != .cancelled else {
          // Of a route planned meanwhile.
          self.buildLateApproach()
          return
        }
        // Without a way found the route is followed all the same.
        self.needsApproach = false
        self.planned?.needsApproach = false
        self.approach = latLons.map { WatchPolyline(coordinates: $0) }
        self.approachDistanceMeters = meters
        self.approachTimeSeconds = seconds
        self.arrivalSeconds = arrival
        self.checkDaylight(force: true)
        if self.isStillWaitingForPosition {
          self.start(byUser: false)
        }
      }
    }
  }

  private func didUpdate(_ state: WatchNavigationState, location: CLLocation) {
    if state.finished {
      let arrivedText = router?.arrivedVoiceText ?? ""
      WristTaps.play(Tap.arrival, .route)
      let endsOuting = core?.endsAtArrival(backMark: destination?.backMark.map { NSNumber(value: $0) }) ?? true
      if endsOuting {
        arrival = summary(reached: true)
        endActivity()
      } else {
        keptName = destination?.outingName ?? ""
      }
      cancel()
      if !endsOuting {
        show(.mark)
      }
      // After the navigation is over, which silences what was being said on the way.
      voice.say(arrivedText)
      return
    }
    let isAtStop = state.stopReached && !stops.isEmpty
    if isAtStop {
      stops.removeFirst()
      keepFollowed(resetsProgress: false)
      show(.stop)
    }
    if state.routeStarted {
      didReachRouteStart(at: location)
    }
    isOnApproach = state.onApproach
    isWrongWay = state.wrongWay
    arrivalSeconds = state.arrivalSeconds
    if isTurnPanelDue != state.turnPanelDue {
      isTurnPanelDue = state.turnPanelDue
    }
    if metersToRoute != state.metersToRoute?.doubleValue {
      metersToRoute = state.metersToRoute?.doubleValue
    }
    rejoinCourse = state.offRoute && state.rejoinCourse >= 0 ? state.rejoinCourse : nil
    routeSnap = state.snapped
      ? RouteSnap(latitudeOffset: state.shownCoordinate.latitude - location.coordinate.latitude,
                  longitudeOffset: state.shownCoordinate.longitude - location.coordinate.longitude,
                  course: state.routeCourse)
      : nil
    let turn = WatchTurn(rawValue: state.turn) ?? .none
    // A stop passed by: one tap, no voice, and nothing of the way back to it until the user answers.
    let isAskedNow = missedStop.update(location, stop: canRemoveStop ? stops.first?.location : nil, state: state)
    let isMuted = missedStop.mutes(state.notice)
    if isAskedNow {
      playNotice(.offRoute, turn: .none)
    } else if !isMuted {
      // A brief turn (wearable::Guidance) too: its side's tap, only its voice is left out.
      playNotice(state.notice, turn: turn)
    }
    // After the turn's tap, which it does not cut off.
    if isAtStop {
      WristTaps.play(Tap.arrival, .route)
    }
    let isTapped = isAskedNow || isAtStop || (!isMuted && state.notice != .none)
    if !isMuted {
      voice.say(state.voiceText)
    }
    askStop(from: location)
    details = WatchNavigationDetails(turn: turn,
                                     roundaboutExit: state.roundaboutExit > 0 ? state.roundaboutExit : nil,
                                     // Off the route the distance is to a turn the user is not heading to.
                                     distanceToTurn: state.onRoute
                                       ? WatchDistance(value: state.distanceToTurnMeters, unit: .meters) : nil,
                                     nextStreet: state.nextStreet.isEmpty ? nil : state.nextStreet,
                                     // On the approach to the route's start; off the route with the way back.
                                     remainingDistance: WatchDistance(value: state.leftMeters, unit: .meters),
                                     remainingTimeSeconds: Int(state.leftSeconds),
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
      distanceMeters = state.leftMeters
      timeSeconds = state.leftSeconds
      routeLeftMeters = state.distanceToEndMeters
      savePace()
      checkDaylight()
    }
    // The sunset before a place ahead, which waits for it.
    showPendingDaylight(isTapped: isTapped)
    if !state.onApproach {
      tellNearAhead(isTapped: isTapped)
    }
    // Off it for sure where the core builds anew (Guidance: off the approach a new approach from here, the route kept,
    // tracks and trails too; off a route by the roads that route anew), as the phone rebuilds, when the core's pauses
    // allow (wearable::RouteRebuild).
    let action: WatchRebuildAction = !leaving.isEmpty || coming != nil
      ? .none : rebuildPolicy.action(at: location.coordinate, offRoute: state.rebuilds, hasMap: state.hasMapHere)
    switch action {
    case .build:
      if state.inBreak {
        rebuildWayBack(from: location)
      } else if state.onApproach {
        rebuildApproach(from: location)
      } else if let destination {
        rebuild(to: destination, from: location)
      } else {
        rebuildPolicy.didBuild(false)
      }
    case .couldNotRebuild:
      if rebuildPolicy.noMap {
        logger.info("No map here to rebuild the route")
      } else {
        logger.info("No route back found six times: still trying after the longest pause and some way moved")
      }
    default:
      break
    }
    couldNotRebuild = rebuildPolicy.couldNotRebuild
    isNoMapToRebuild = couldNotRebuild && rebuildPolicy.noMap
  }

  private func show(_ what: Reached) {
    reached = what
    reachedTask?.cancel()
    reachedTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(Constants.stopReachedSeconds))
      guard !Task.isCancelled else { return }
      self?.reached = nil
    }
  }

  /// The climbing left on the route: the core's, as every climb told along it (wearable::GetAscentLeft; D1).
  private func remainingAscent(distanceToEnd: Double) -> Int? {
    guard let elevation, let total = elevation.distances.last?.doubleValue else { return nil }
    let left = WatchRouter.ascentLeft(distances: elevation.distances, cumAscents: elevation.cumAscents,
                                      passed: total - distanceToEnd)
    return Int(left.rounded())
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
    switch notice {
    case .approaching:
      WristTaps.play(Tap.approaching, .turn)
    case .turn:
      switch turn {
      case .left, .sharpLeft, .slightLeft, .uTurnLeft, .exitHighwayLeft: WristTaps.play(Tap.left, .turn)
      case .right, .sharpRight, .slightRight, .uTurnRight, .exitHighwayRight: WristTaps.play(Tap.right, .turn)
      default: WristTaps.play(Tap.otherTurn, .turn)
      }
    case .turnAround:
      WristTaps.play(Tap.turnAround, .turn)
    case .routeStart:
      WristTaps.play(Tap.routeStart, .route)
    case .offRoute:
      WristTaps.play(Tap.offRoute, .route)
    case .backOnRoute:
      WristTaps.play(Tap.backOnRoute, .route)
    case .none:
      break
    @unknown default:
      break
    }
  }

  /// At the route's start after the approach: told, the approach gone, the workout measured from here unless
  /// it took the approach in.
  private func didReachRouteStart(at location: CLLocation) {
    approach = nil
    // One under way was started long ago.
    isRouteStarted = !isUnderWay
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
      if let activity {
        startCore(type: activity.type, kind: activity.kind, isFree: false, name: destination?.name ?? "")
      }
      addToCore(location)
      workout.beginCollecting()
    }
    // A recovery does not lead back to the start.
    isOnApproach = false
    keepFollowed(resetsProgress: false)
  }

  private var routeStartedTask: Task<Void, Never>?

  /// A new approach from where the user is to the route's start, the route kept.
  private func rebuildApproach(from location: CLLocation) {
    guard let router else {
      rebuildPolicy.didBuild(false)
      return
    }
    let user = location.coordinate
    let number = routeNumber
    isRerouting = true
    // Quietly: the route is not entered yet, nothing is said off the approach (run G2), as on Wear OS.
    queue.async {
      let result = router.buildApproach(from: user)
      let latLons = router.approachLatLons
      DispatchQueue.main.async {
        guard number == self.routeNumber else { return }
        self.isRerouting = false
        self.rebuildPolicy.didBuild(result == .success)
        guard result == .success else { return }
        self.approach = latLons.map { WatchPolyline(coordinates: $0) }
        self.keepFollowed(resetsProgress: false)
        // The latest position, not the one from before the build: an old one would begin the quiet seconds after a new
        // approach in the past (review 5, P2-1).
        self.update(self.lastLocation ?? location)
      }
    }
  }

  /// Off the way in a break of a way back: another way over it, the rest as it was; quietly, the way there was only a
  /// proposal.
  private func rebuildWayBack(from location: CLLocation) {
    guard let router else {
      rebuildPolicy.didBuild(false)
      return
    }
    let user = location.coordinate
    let number = routeNumber
    isRerouting = true
    queue.async {
      let result = router.rebuildWayBack(from: user)
      let route = Route(latLons: router.routeLatLons, distance: router.routeDistanceMeters,
                        time: router.routeTimeSeconds, elevation: router.routeElevation,
                        composition: router.routeComposition, breaks: router.wayBackBreaks.map(\.doubleValue))
      DispatchQueue.main.async {
        guard number == self.routeNumber else { return }
        self.didRebuild(result, route: route, from: location)
      }
    }
  }

  private func rebuild(to destination: Destination, from location: CLLocation) {
    guard let router else {
      rebuildPolicy.didBuild(false)
      return
    }
    isRerouting = true
    if !missedStop.isAsked {
      voice.say(router.recalculatingVoiceText)
    }
    buildAnew(to: destination, from: location, stops: stops, isGoingOn: false) { result, route in
      self.didRebuild(result, route: route, from: location)
    }
  }

  /// While navigating, the route followed kept until the new one is there.
  private func buildAnew(to destination: Destination, from location: CLLocation, stops: [Stop], isGoingOn: Bool,
                         _ onBuilt: @escaping @MainActor (WatchRouteResult, Route) -> Void) {
    guard let router else { return }
    let start = location.coordinate
    let points = stops.map(\.location)
    let number = routeNumber
    queue.async {
      let result = router.buildRoute(from: start, via: points, to: destination.coordinate, type: destination.type,
                                     isGoingOn: isGoingOn, knownRoads: nil)
      let route = Route(latLons: router.routeLatLons, distance: router.routeDistanceMeters,
                        time: router.routeTimeSeconds, elevation: router.routeElevation,
                        composition: router.routeComposition, ground: router.groundSegments,
                        knownRoads: router.knownRoads)
      DispatchQueue.main.async {
        // Another route meanwhile, by the user.
        guard number == self.routeNumber else { return }
        onBuilt(result, route)
      }
    }
  }

  private func didRebuild(_ result: WatchRouteResult, route: Route, from location: CLLocation) {
    isRerouting = !leaving.isEmpty
    guard result == .success, let latLons = route.latLons else {
      rebuildPolicy.didBuild(false)
      logger.info("No route back: \(result.rawValue)")
      return
    }
    rebuildPolicy.didBuild(true)
    follow(route, along: latLons, from: location)
  }

  private func follow(_ route: Route, along latLons: Data, from location: CLLocation) {
    routeBreaks = route.breaks
    routeGround = route.ground
    knownRoads = route.knownRoads
    self.route = WatchPolyline(coordinates: latLons)
    routeMeters = route.distance
    routeLeftMeters = route.distance
    keepFollowed()
    findAhead()
    elevation = route.elevation
    composition = route.composition
    // The latest position, as after an approach rebuild.
    update(lastLocation ?? location)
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

/// What a workout was, as its journal's header keeps it: to take it again on a recovery. Its third field, once whether
/// it was along a trail or a track, then a hike, keeps its place, written 0 and not read.
struct WorkoutRouteId {
  var type: WatchRouteType
  var isFree: Bool
  var name: String

  init(type: WatchRouteType, isFree: Bool, name: String) {
    self.type = type
    self.isFree = isFree
    self.name = name
  }

  /// A drive or a ride on public transport of an older version is recovered as a walk, as on Wear OS.
  init(text: String) {
    let parts = text.split(separator: ";", maxSplits: 3, omittingEmptySubsequences: false).map(String.init)
    type = parts.first.flatMap(Int.init).flatMap(WatchRouteType.init(kept:)) ?? .pedestrian
    isFree = parts.count > 1 && parts[1] == "1"
    name = parts.count > 3 ? parts[3] : ""
  }

  var text: String { "\(type.rawValue);\(isFree ? 1 : 0);0;\(name)" }
}

/// The route a workout follows, kept beside its journal while it is followed: a workout recovered after the app was
/// killed takes it again from where the user is. The built line itself, so that roads, a trail, a track or a round
/// trip come back the same.
struct FollowedRoute: Codable {
  struct Stop: Codable {
    var name: String
    var latitude: Double
    var longitude: Double
  }

  var routeType: Int
  var name: String
  var line: WatchPolyline
  /// The stops not passed yet; none in files from before they were kept.
  var stops: [Stop]?
  /// By the roads to its stops and finish: recovered, built anew from the user by the roads, as before the kill (C1);
  /// a trail, a track or a file from before it was kept (nil) goes on along its line.
  var roads: Bool?
  /// Entered at its nearest point, the first of its line, rather than at the start of the trail or track; nil in files
  /// from before it was kept.
  var entersAtNearest: Bool?
  /// The way to its start while it is not reached, shown after a kill on it until the first fix; nil without one.
  var approach: WatchPolyline?
  /// The breaks of a way back (`Navigator.routeBreaks`); nil for any other route.
  var breaks: [Double]?
  /// `Navigator.Destination.outingName` of a way back; nil for any other route and in files from before it was kept.
  var outingName: String?
  /// `Navigator.Destination.backMark`; nil for any other route and in files from before it was kept.
  var backMark: Int?
  /// `Navigator.wasStartMarked`; nil in files from before it was kept.
  var isStartMarked: Bool?
  /// `WatchRouter.knownRoads` of another way than the usual one: built anew without them the route turns back to it;
  /// nil in files from before it was kept.
  var knownRoads: String?
  /// Its start not reached yet, whether the workout waits for it or not; nil in files from before it was kept.
  var isOnApproach: Bool?
  /// `Navigator.isUnderWay`; nil in files from before it was kept.
  var isUnderWay: Bool?

  init(type: WatchRouteType, name: String, line: WatchPolyline, stops: [Stop], isRoads: Bool, entersAtNearest: Bool,
       approach: WatchPolyline?, breaks: [Double]?, outingName: String?, backMark: Int?, isStartMarked: Bool,
       knownRoads: String, isOnApproach: Bool, isUnderWay: Bool) {
    routeType = type.rawValue
    self.name = name
    self.line = line
    self.stops = stops
    roads = isRoads
    self.entersAtNearest = entersAtNearest
    self.approach = approach
    self.breaks = breaks
    self.outingName = outingName
    self.backMark = backMark
    self.isStartMarked = isStartMarked
    self.knownRoads = knownRoads
    self.isOnApproach = isOnApproach
    self.isUnderWay = isUnderWay
  }

  var isRoads: Bool { roads ?? false }

  var type: WatchRouteType { WatchRouteType(kept: routeType) ?? .pedestrian }

  /// None for a route by car or public transport of an older version, as on Wear OS: the watches follow neither.
  static func load(from url: URL) -> FollowedRoute? {
    guard let data = try? Data(contentsOf: url),
          let route = try? JSONDecoder().decode(FollowedRoute.self, from: data),
          route.line.latLons.count > 1, WatchRouteType(kept: route.routeType) != nil else { return nil }
    return route
  }

  func save(to url: URL) {
    try? JSONEncoder().encode(self).write(to: url, options: .atomic)
  }
}
