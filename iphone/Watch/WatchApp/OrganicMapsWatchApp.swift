import Combine
import CoreLocation
import os
import SwiftUI
import WatchKit

@main
struct OrganicMapsWatchApp: App {
  @WKApplicationDelegateAdaptor private var delegate: WatchAppDelegate
  @StateObject private var app = AppModel.shared

  var body: some Scene {
    WindowGroup {
      RootScreen(countdown: app.navigator.countdown)
        .modifier(CancelDownloadDialog())
        .modifier(MapPalette())
        .environmentObject(app)
        .environmentObject(app.map)
        .environmentObject(app.phone)
        .environmentObject(app.library)
        .environmentObject(app.navigator)
        .environmentObject(app.navigator.workout)
        .environmentObject(app.navigator.voice)
        .environmentObject(app.downloader)
        .environmentObject(app.draft)
        .onOpenURL { url in
          // A touch on the iPhone's Live Activity in the Smart Stack.
          if url == WatchProtocol.navigationLink {
            app.openPhoneRoute()
          } else if let link = WidgetLink(url) {
            app.open(link)
          }
        }
    }
  }
}

/// Hands background URLSession events to the map downloader, what the phone sent in the background to the phone
/// link, and a workout of a killed app to Health's recovery.
final class WatchAppDelegate: NSObject, WKApplicationDelegate {
  /// The system relaunched the app killed during a workout: Health's session is taken back.
  func handleActiveWorkoutRecovery() {
    Task { @MainActor in AppModel.shared.navigator.handleHealthRecovery() }
  }

  func handle(_ backgroundTasks: Set<WKRefreshBackgroundTask>) {
    for task in backgroundTasks {
      if let task = task as? WKURLSessionRefreshBackgroundTask {
        Task { @MainActor in MapDownloader.shared.handle(task) }
      } else if let task = task as? WKWatchConnectivityRefreshBackgroundTask {
        Task { @MainActor in AppModel.shared.phone.handle(task) }
      } else {
        task.setTaskCompletedWithSnapshot(false)
      }
    }
  }
}

/// Screens pushed over the map.
/// Trails under a tap on the map, the one shown, and where the user tapped: the way along it starts there. One from the
/// list was not tapped.
struct TrailPreview {
  var trails: [WatchTrail]
  var index = 0
  var entry: CLLocationCoordinate2D?

  var trail: WatchTrail { trails[index] }

  func flipped(by step: Int) -> TrailPreview {
    var other = self
    other.index = (index + step + trails.count) % trails.count
    return other
  }
}

/// A point or a named object selected on the map, as the phone's place page shows it.
/// The way of a workout shown on the map from its summary, as a tapped trail: its card and a start along it.
struct WayPreview {
  var summary: WorkoutSummary

  var name: String {
    summary.name.isEmpty ? summary.start.formatted(date: .abbreviated, time: .shortened) : summary.name
  }

  /// Followed by its way of travel; an old one of a kind gone from the watches on foot, as on Wear OS.
  var followedType: WatchRouteType {
    summary.type ?? .pedestrian
  }
}

struct SelectedPlace: Identifiable {
  let id = UUID()
  var name: String?
  var coordinate: CLLocationCoordinate2D
  /// The object of the map, to tell about it.
  var place: WatchPlace?
  /// A point of the planned route: the start chosen on the map, a stop or the finish.
  var routePoint: Navigator.Stop?
  var pointKind = Navigator.PointKind.stop
  /// The point the direction to which is shown, by its mark: to clear it.
  var isDirection = false
  /// By a long tap: moving the map then goes on choosing, the mark over the point (AppModel.startPicking).
  var isLongTapped = false
}

extension SelectedPlace {
  /// On the map already: the selection needs no other, the card shows it too.
  var hasMark: Bool {
    routePoint != nil || isDirection
  }

  init(_ point: (stop: Navigator.Stop, kind: Navigator.PointKind)) {
    self.init(name: point.stop.name, coordinate: point.stop.coordinate, routePoint: point.stop, pointKind: point.kind)
  }
}

enum Screen: Hashable {
  case menu
  case maps
  case phoneMaps
  case bookmarks
  case collection(UInt64)
  /// A bookmark or a track by its index in the collection.
  case bookmark(UInt64, Int)
  case track(UInt64, Int)
  case trails
  /// Maps to download from the servers; a group of them, or the root for nil.
  case download(String?)
  case trail(WatchTrail)
  /// The built route before the start.
  case routeOverview
  /// An end of it to choose.
  case routeEnd(WatchRouteEnd)
  case navigationStats
  /// All that lies ahead on the route.
  case ahead
  case navigations
  case startWorkout
  case navigation(UUID)
  case layers
  case settings
  case routeOptions
  /// The phone's lists, to get the tracks of GPX and KML files opened there.
  case importTracks
  case search
  /// A round trip by its length and what is wished of it.
  case loop
  case loopWish(LoopWish)
  /// Places found by a query: a name typed or dictated, or a category's.
  case searchResults(String, isCategory: Bool)
}

/// Connects the phone link, the stored data and the map.
@MainActor
final class AppModel: ObservableObject {
  /// The one model, also for the Action button's intents (WatchIntents.swift), which run in the app.
  static let shared = AppModel()

  let map = MapModel()
  let phone = PhoneLink()
  let library = WatchLibrary()
  let navigator = Navigator()
  let downloader = MapDownloader.shared
  /// A route by points, beside the navigator.
  private(set) lazy var draft = RouteDraft(navigator: navigator, map: map)
  /// Data versions of the maps on the watch and of the downloadable ones, to offer updates.
  @Published private(set) var mapVersions: [String: Int64] = [:]
  /// Maps whose files the core could not read: not on the map, downloaded again from the list.
  @Published private(set) var brokenMaps = Set<String>()
  @Published private(set) var catalogVersion: Int64 = 0
  @Published var path: [Screen] = [] {
    didSet {
      navigator.isMapSeen = path.isEmpty
    }
  }

  /// Phone maps and bookmark lists requested but not received yet.
  @Published private(set) var pendingMaps = Set<String>()
  @Published private(set) var pendingCollections = Set<UInt64>()
  /// The place selected on the map, shown by a card over it, as the phone's place page preview: the route
  /// from or to it right there, its details by a tap on the card.
  @Published var selection: SelectedPlace? {
    didSet {
      // The pin over the map's center marks the point instead, or its own mark.
      map.setSelection(pin != nil || selection?.hasMark == true ? nil : selection?.coordinate)
      // Clear of its card and buttons, which come with it (C3); the map does not go to a far point of the direction.
      let isFar = selection?.isDirection == true && !map.direction.isTargetSeen
      map.setFocus(isFar ? nil : selection?.coordinate)
      if selection == nil {
        pin = nil
        isPlaceDialOpen = false
      }
      selectionInfo = nil
      selectionElevation = nil
      guard let selection else { return }
      Task {
        let info = if let object = selection.place {
          await map.info(of: object)
        } else {
          WatchPlaceInfo?.none
        }
        let elevation = await map.elevation(at: selection.coordinate)
        guard self.selection?.id == selection.id else { return }
        selectionInfo = info
        // The object's own height when it has one, as a summit's, the terrain's otherwise.
        selectionElevation = info?.elevation?.doubleValue ?? elevation
      }
    }
  }

  /// A tap dropped a pin on this point of the map: it marks the selection there and moves with the map.
  @Published private(set) var pin: CLLocationCoordinate2D?

  @Published private(set) var selectionInfo: WatchPlaceInfo?
  @Published private(set) var selectionElevation: Double?
  /// The selected place with its details, over the map.
  @Published var placeDetails: SelectedPlace?
  /// What can be done with the selected place is shown over the map (PlaceDial).
  @Published var isPlaceDialOpen = false

  /// Named by its coordinates only.
  var isSelectionUnnamed: Bool {
    guard let selection else { return false }
    return selectionInfo.map(\.title.isEmpty) ?? true && selection.name == nil && selection.routePoint?.name == nil
  }

  /// What the selected place is called: its name, its kind, the route point's name, or its coordinates.
  var selectionTitle: String {
    guard let selection else { return "" }
    if let info = selectionInfo, !info.title.isEmpty {
      return info.title
    }
    return selection.name ?? selection.routePoint?.name ?? Self.coordinatesText(selection.coordinate)
  }

  static func coordinatesText(_ coordinate: CLLocationCoordinate2D) -> String {
    String(format: "%.5f, %.5f", coordinate.latitude, coordinate.longitude)
  }

  static func isCoordinatesText(_ text: String) -> Bool {
    text.wholeMatch(of: /-?\d+\.\d{5}, -?\d+\.\d{5}/) != nil
  }

  /// Takes the selected route point out of the route, as the phone's "Remove stop".
  func removeSelectedRoutePoint() {
    guard let selection, let point = selection.routePoint else { return }
    self.selection = nil
    switch selection.pointKind {
    case .start: navigator.setStart(nil)
    case .stop: navigator.removeStop(point)
    case .finish: navigator.removeFinish()
    }
  }

  /// The map of the region in the middle of the screen when it is not on the watch, as the phone offers to
  /// download the country seen; only zoomed in to where the country maps are drawn, not on the way.
  @Published private(set) var missingMap: WatchCatalogNode?
  /// Maps whose card the user closed: not offered again until the app starts anew.
  private var declinedMaps = Set<String>()

  /// The card of the missing map is closed: the map stays usable around it.
  func declineMissingMap() {
    guard let node = missingMap else { return }
    declinedMaps.insert(node.nodeId)
    missingMap = nil
  }

  private func updateMissingMap() async {
    let countryMapsZoom = 10.0
    // Not behind the note that asks for the location: where the user is comes after it.
    guard !map.isAskingLocation, map.zoom >= countryMapsZoom, navigator.phase == .idle, navigator.activity == nil,
          let node = await downloader.map(at: map.center), !declinedMaps.contains(node.nodeId),
          !hasMap(node.nodeId) else {
      missingMap = nil
      return
    }
    if missingMap?.nodeId != node.nodeId {
      missingMap = node
    }
  }

  /// Trails found around the user, nil while searching.
  @Published private(set) var trails: [WatchTrail]?

  /// Search over the maps on the watch, made once the map is drawn or a search is opened before that.
  @Published private(set) var search: WatchSearch?
  private var isMakingSearch = false

  /// Off the main thread: reading the categories takes longer than drawing the first tiles.
  func makeSearch() {
    guard search == nil, !isMakingSearch else { return }
    isMakingSearch = true
    map.withMap { [weak self] map in
      let made = WatchSearch(map: map, languageTag: Locale.current.identifier(.bcp47))
      DispatchQueue.main.async {
        made.mapsChanged()
        self?.search = made
      }
    }
  }

  /// The last queries typed, the newest first, as the phone's search history.
  @Published private(set) var searchHistory: [String] = UserDefaults.standard.stringArray(forKey: AppModel.searchHistoryKey) ?? []
  private static let searchHistoryKey = "WatchSearchHistory"

  func rememberSearch(_ query: String) {
    let maxCount = 10
    searchHistory = Array(([query] + searchHistory.filter { $0 != query }).prefix(maxCount))
    UserDefaults.standard.set(searchHistory, forKey: Self.searchHistoryKey)
  }

  /// A found place on the map with its card, from where the route from or to it is planned; the next point of a route by
  /// points.
  func show(_ found: WatchFoundPlace) {
    if draft.isOpen {
      draft.put(at: found.coordinate, name: found.name)
      showOnMap([(found.coordinate.latitude, found.coordinate.longitude)])
      return
    }
    showOnMap([(found.coordinate.latitude, found.coordinate.longitude)])
    selection = SelectedPlace(name: found.name.isEmpty ? nil : found.name, coordinate: found.coordinate,
                              place: found.place)
  }

  private var subscriptions = Set<AnyCancellable>()
  private var widgets: WidgetUpdates?

  /// A recording, as the menu's "Record Track": the map at the position. Not without the location access: it would
  /// stand at 0 m (watchos-2 N2).
  func startRecording(kind: WatchWorkoutKind, alwaysCountsDown: Bool = false) {
    let retry = { [weak self] in self?.startRecording(kind: kind, alwaysCountsDown: alwaysCountsDown) ?? () }
    guard map.canLocate(retry: retry) else { return }
    path.removeAll()
    navigator.countdown.run(kind: kind, isOutingRunning: navigator.activity != nil,
                            always: alwaysCountsDown) { [navigator, map] in
      navigator.startWorkout(kind: kind)
      map.showMyPosition()
    }
  }

  /// Opened by a widget. At rest a recording begins, always with the countdown: a touch of the watch face by accident is
  /// called off by it. An outing, one to recover too, and a countdown are only shown.
  func open(_ link: WidgetLink) {
    path.removeAll()
    placeDetails = nil
    guard link.isStart(isOutingRunning: navigator.activity != nil, isCountingDown: navigator.countdown.shown != nil)
    else { return }
    var kind = Navigator.startKind
    if link != .record {
      kind = link == .ride ? .ride : .walk
      // The user's choice, as in the recording menu.
      navigator.rememberChosen(kind)
    }
    selection = nil
    navigator.arrival = nil
    startRecording(kind: kind, alwaysCountsDown: true)
  }

  /// A mark where the user is, a waypoint of the way (the Mark card, the Action button during a workout): the outing's,
  /// told and on the map at once, and a place of My Places named by its time. The same spot again is the same mark.
  func markPlace() {
    // The Action button's second press before the start: at once.
    if navigator.countdown.shown != nil {
      navigator.countdown.skip()
      return
    }
    // None yet, at the start or after a relaunch: the outing's mark waits for the first one.
    let place = map.myLocation?.coordinate ?? kCLLocationCoordinate2DInvalid
    let name = Date.now.formatted(date: .abbreviated, time: .shortened)
    let save = { [library] (coordinate: CLLocationCoordinate2D) in
      library.save(name: name, latitude: coordinate.latitude, longitude: coordinate.longitude)
    }
    // On the approach to a route's start: a place only.
    if navigator.dropMark(at: place, onPlaced: save) == nil, CLLocationCoordinate2DIsValid(place) {
      save(place)
      WristTaps.play(.click)
    }
  }

  private init() {
    phone.onMapReceived = { [weak self] url, id in
      guard let self else { return }
      map.installMap(from: url, id: id) { [weak self] in
        self?.pendingMaps.remove(id)
        self?.library.reloadMaps()
        // A transfer that woke the app in the background is done once the map is in place.
        self?.phone.completeConnectivityTasks()
      }
      // The phone sends the map; its terrain and the world maps come from the servers, as with a map
      // downloaded here.
      downloadWorldMapsIfMissing()
      Task { [weak self] in
        guard let self else { return }
        await downloader.download(terrain: missingTerrain(of: [id]))
      }
    }
    phone.onBookmarksReceived = { [weak self] bookmarks in
      self?.pendingCollections.remove(bookmarks.categoryId)
      self?.library.add(bookmarks)
    }
    library.$collections
      .sink { [weak self] collections in
        self?.map.setCollections(collections)
        // The marks shown on the map are those the route may pass, in the list of what lies ahead.
        let bookmarks = collections.filter(\.isVisible).flatMap(\.bookmarks.bookmarks)
        self?.navigator.aheadMarks = (WatchPolyline(latLons: bookmarks.map { ($0.latitude, $0.longitude) }).coordinates,
                                      bookmarks.map(\.name))
      }
      .store(in: &subscriptions)
    // Where the maps on the watch are, seen zoomed out; and a map to download where there is none.
    library.$maps
      .sink { [weak self] maps in
        guard let self else { return }
        let ids = maps.map(\.id).filter { !Self.worldMaps.contains($0) }
        Task {
          await self.map.setRegions(self.downloader.borders(of: ids))
          await self.updateMissingMap()
        }
      }
      .store(in: &subscriptions)
    map.cameraMoves
      .merge(with: navigator.$phase.map { _ in () }.eraseToAnyPublisher())
      .debounce(for: .milliseconds(400), scheduler: RunLoop.main)
      .sink { [weak self] in Task { await self?.updateMissingMap() } }
      .store(in: &subscriptions)
    map.onMapsChanged = { [weak self] core in
      guard let self else { return }
      search?.mapsChanged()
      self.navigator.mapsDidChange(core)
      draft.mapsDidChange()
      mapVersions = core.versions
      brokenMaps = core.brokenIds
    }
    map.onDrawn = { [weak self] in self?.makeSearch() }
    downloader.onDownloaded = { [weak self] url, id in
      guard let self else { return }
      map.installMap(from: url, id: id) { [weak self] in self?.library.reloadMaps() }
    }
    downloader.onTerrainDownloaded = { [weak self] url, block in
      self?.map.installTerrain(from: url, block: block)
    }
    Task { [weak self] in
      guard let self else { return }
      catalogVersion = await downloader.dataVersion
    }
    draft.onAwaited = { [weak self] in self?.buildAwaitedDraft(isRound: $0) }
    map.onLocation = { [weak self] location, earlier in
      guard let self else { return }
      navigator.distanceFilterMeters = map.distanceFilterMeters
      navigator.isGpsResting = map.isGpsResting
      navigator.update(location, earlier: earlier)
      if map.direction.isReached(at: location.coordinate) {
        tellPointReached()
      }
    }
    map.onMotion = { [weak self] isStill in
      self?.navigator.motionChanged(isStill: isStill)
    }
    map.onPowerPlan = { [weak self] in
      guard let self else { return }
      navigator.powerPlanChanged(distanceFilter: map.distanceFilterMeters, resting: map.isGpsResting)
    }
    navigator.$approach
      .combineLatest(navigator.$recoveredApproach) { $0 ?? $1 }
      .removeDuplicates()
      .sink { [weak self] approach in self?.map.setApproach(approach) }
      .store(in: &subscriptions)
    navigator.$resumedAt
      .sink { [weak self] coordinate in
        if let coordinate {
          self?.map.follow(from: coordinate)
        } else {
          self?.map.forgetResumed()
        }
      }
      .store(in: &subscriptions)
    navigator.$workoutMark
      .removeDuplicates()
      .sink { [weak self] mark in self?.map.setWorkoutMark(mark) }
      .store(in: &subscriptions)
    navigator.$marks
      .removeDuplicates()
      .sink { [weak self] marks in self?.map.setOutingMarks(marks) }
      .store(in: &subscriptions)
    navigator.$destination
      .map { $0?.type == .bicycle }
      .removeDuplicates()
      .sink { [weak self] isBicycle in self?.map.setBicycle(isBicycle) }
      .store(in: &subscriptions)
    navigator.$routeSnap
      .removeDuplicates()
      .sink { [weak self] snap in self?.map.setRouteSnap(snap) }
      .store(in: &subscriptions)
    // From the countdown on: the precise positions and the heart rate are there by the start.
    navigator.countdown.onChanged = { [navigator, map] kind in
      map.isPositionAwaited = kind != nil || navigator.isWaitingForPosition
      if let kind {
        navigator.workout.prepare(for: kind)
      } else {
        navigator.workout.endPrepared()
      }
    }
    navigator.$activity
      .combineLatest(navigator.countdown.$shown)
      .map { $0 != nil || $1 != nil }
      .removeDuplicates()
      .sink { [weak self] isActive in self?.map.setActive(isActive) }
      .store(in: &subscriptions)
    hasDirection = map.direction.isSet
    // A workout the killed app left: asked about over the map (RecoveryNote).
    navigator.checkRecovery()
    widgets = WidgetUpdates(navigator: navigator)
    navigator.$phase
      .sink { [weak self] phase in
        if phase != .building {
          self?.plannedTrail = nil
        }
        self?.map.hideDirection(phase != .idle)
        if phase == .idle {
          // Once the navigator is.
          Task { self?.reopenDraft() }
        }
        if phase == .navigating {
          self?.dropDirection()
          // Looked at before it: not shown again after it.
          self?.dropShown()
          self?.foundLoops = nil
        }
        if let loop = self?.navigator.loop, self?.foundLoops?.loops.contains(loop) == true {
          self?.foundLoops?.chosen = loop
        }
      }
      .store(in: &subscriptions)
    navigator.$stops
      .combineLatest(navigator.$startPoint, navigator.$waitingDestination, navigator.$plannedPoints)
      .combineLatest(navigator.$replacedPoints)
      .sink { [weak self, navigator] points, replaced in
        let (stops, start, finish, planned) = points
        let shown = replaced ?? (stops, start)
        self?.map.setStops(shown.stops.map(\.coordinate), start: shown.start?.coordinate, finish: finish?.coordinate,
                           planned: planned.last, wasStartMarked: navigator.wasStartMarked)
      }
      .store(in: &subscriptions)
    navigator.$plannedPoints
      .dropFirst()
      .sink { [weak self, navigator] in self?.map.setPlanned($0, isWhole: navigator.showsWhole) }
      .store(in: &subscriptions)
    navigator.$otherWays
      .map(\.found)
      .removeDuplicates()
      .sink { [weak self] in self?.map.setOtherWays($0) }
      .store(in: &subscriptions)
    map.pickStops = { [navigator] in
      guard navigator.canRemoveStop else { return [] }
      return navigator.stops.map { WatchMapBookmark(coordinate: $0.coordinate, argb: 0, name: $0.name) }
    }
    // A route built on the watch is shown instead of the phone's. The map moves to a route when it is
    // new, not back to the phone's one when the route of the watch ends.
    var lastPolyline: WatchPolyline?
    var lastPhonePolyline: WatchPolyline?
    // What the phone sent goes with the send. Planned again on the phone, it has no line for a while: then there is
    // nothing to show, and it is back with the line.
    phone.$routeState
      .sink { [weak self] state in
        guard let self else { return }
        if state.navigationKey == 0 {
          isPhoneRouteTaken = false
        }
        showTakenPhoneRoute(of: state)
      }
      .store(in: &subscriptions)
    // A route the user sent from the iPhone: shown when the watch is free, asked about otherwise; only in front, so
    // one that came in the background is taken in as the app comes up (phoneRouteInView). The first value is the
    // link's empty state, before the phone's is read.
    phone.$routeState
      .map(\.navigationKey)
      .dropFirst()
      .removeDuplicates()
      .receive(on: DispatchQueue.main) // The link's state is the new one only after it is published.
      .sink { [weak self] key in self?.phoneRouteChanged(key) }
      .store(in: &subscriptions)
    phone.$routeState
      .combineLatest(navigator.$route.combineLatest(navigator.$recoveredLine), navigator.$phase, $isShowingPhoneRoute)
      .map { phoneState, routes, phase, isShowingPhoneRoute in
        let (route, recoveredLine) = routes
        // A recovered route's line until it is built again: the map stays at the last position (run 2 N5).
        if route == nil, let recoveredLine {
          return (WatchRouteState(polyline: recoveredLine), false, true)
        }
        return (route.map { WatchRouteState(polyline: $0, isNavigating: phase == .navigating) }
          ?? (isShowingPhoneRoute ? phoneState : WatchRouteState()), route == nil, false)
      }
      .removeDuplicates { (old: (WatchRouteState, Bool, Bool), new: (WatchRouteState, Bool, Bool)) in old.0 == new.0 }
      .sink { [weak self] state, isPhone, isRecovered in
        let isNew = isPhone ? state.polyline != lastPhonePolyline : state.polyline != lastPolyline
        if isPhone {
          lastPhonePolyline = state.polyline
        }
        lastPolyline = state.polyline
        guard let self else { return }
        let points = isPhone ? [] : [navigator.startPoint].compactMap(\.self) + navigator.stops
        map.setRoute(state, breaks: isPhone ? [] : navigator.routeBreaks, ground: isPhone ? [] : navigator.routeGround,
                     name: isPhone ? "" : navigator.routeName, points: points.map(\.coordinate),
                     isNew: isNew && !isRecovered, isWhole: isPhone || navigator.showsWhole)
      }
      .store(in: &subscriptions)
    phone.start()
  }

  /// The phone's route on the watch's map, as it came or as the user took it from the menu: the watch and the phone
  /// plan their routes apart.
  @Published private(set) var isShowingPhoneRoute = false
  /// Until the send ends, the user hides it or something replaces it. As isPhoneRouteOnMap on Wear OS.
  private var isPhoneRouteTaken = false {
    didSet { showTakenPhoneRoute(of: phone.routeState) }
  }

  private func showTakenPhoneRoute(of state: WatchRouteState) {
    let isShown = isPhoneRouteTaken && state.polyline != nil
    if isShowingPhoneRoute != isShown {
      isShowingPhoneRoute = isShown
    }
  }

  /// Back to the map, there.
  func show(_ coordinate: CLLocationCoordinate2D) {
    path = []
    map.show(coordinate)
  }

  func showPhoneRoute() {
    isOfferingPhoneRoute = false
    phoneRouteAwaitsMap = false
    guard let polyline = phone.routeState.polyline else {
      // Accepted while the phone plans it again: there with its line.
      isPhoneRouteTaken = phone.routeState.navigationKey != 0
      return
    }
    dropDirection()
    // It is what is looked at now.
    selection = nil
    dropShown()
    isPhoneRouteTaken = true
    if isPhoneGuiding {
      // The map follows the position, as on an outing of the watch's own.
      path.removeAll()
      map.showMyPosition()
    } else {
      showOnMap(polyline.latLons)
    }
  }

  func showWholePhoneRoute() {
    phone.routeState.polyline.map { showOnMap($0.latLons) }
  }

  /// The iPhone navigates and its route is shown, the watch's own aside: its numbers are in the panel, going on with
  /// the watch and the stop in the menus.
  var isPhoneGuiding: Bool {
    isShowingPhoneRoute && navigator.phase == .idle && phone.routeState.isNavigating
  }

  /// The route the iPhone sent that the watch took in last, by its key (WatchRouteState.navigationKey), kept across
  /// launches: an arrival is taken in once, not again after a drop of the phone's state or a relaunch.
  private static let seenRouteKey = "WatchPhoneRouteSeen"
  /// What the iPhone sent and the user hid on the watch, by its key: not shown again by itself until the phone ends
  /// it, also after a relaunch.
  private static let hiddenRouteKey = "WatchPhoneRouteHidden"

  /// The recovery question was answered with Save: the summary after it does not ask about a short workout again.
  var isRecoverySaved = false
  /// The iPhone sent a route while the watch guides its own, records a workout or shows another screen: nothing is
  /// replaced before the user accepts it.
  @Published var isOfferingPhoneRoute = false

  /// The app came to the front: a route sent meanwhile arrives now. Nothing sent is told by the link alone: as the app
  /// starts its state is not read yet, and a route taken in before a kill would come as a new one.
  func phoneRouteInView() {
    let key = phone.routeState.navigationKey
    if key != 0 {
      phoneRouteChanged(key)
    }
  }

  /// When the user touched the iPhone's Live Activity: the iPhone's state may be read only after it.
  private var phoneRouteAskedAt = Date.distantPast
  private static let askedPhoneRouteWait: TimeInterval = 10

  /// The user's own wish to see the iPhone's navigation: shown also when it was put off before.
  func openPhoneRoute() {
    phoneRouteAskedAt = .now
    phoneRouteInView()
  }

  /// Answered before anything the iPhone sent: the workout a killed app left first of all, then what else is asked or
  /// told in a sheet, the countdown and a summary. The system's alert closes a sheet under it unanswered and is then
  /// gone itself. The send waits and is taken in after the answer by the usual rules (RootScreen).
  var holdsPhoneRoute: Bool {
    navigator.recovered != nil || navigator.countdown.shown != nil || navigator.arrival != nil ||
      navigator.missingMaps?.blocksRoute == true || navigator.errorKey != nil || navigator.workout.isAskingHealth ||
      map.isAskingLocation || map.isTellingLocationOff || map.isAskingMotion
  }

  private var phoneRouteAwaitsAnswer = false

  /// Nothing holds the iPhone's route any more.
  func phoneRouteLetIn() {
    if phoneRouteAwaitsAnswer {
      phoneRouteInView()
    }
  }

  /// What the iPhone sent came, went or changed (by its key). A new one arrives: shown when the watch is free,
  /// asked about otherwise; one already taken in is shown again as the app comes up, unless the user hid it.
  private func phoneRouteChanged(_ key: Int64) {
    let defaults = UserDefaults.standard
    guard key != 0 else {
      defaults.removeObject(forKey: Self.seenRouteKey)
      defaults.removeObject(forKey: Self.hiddenRouteKey)
      isOfferingPhoneRoute = false
      phoneRouteAwaitsMap = false
      phoneRouteAwaitsAnswer = false
      return
    }
    guard WKApplication.shared().applicationState != .background, phone.routeState.polyline != nil else { return }
    phoneRouteAwaitsAnswer = holdsPhoneRoute
    if phoneRouteAwaitsAnswer {
      return
    }
    let isAsked = Date.now.timeIntervalSince(phoneRouteAskedAt) < Self.askedPhoneRouteWait
    if isAsked, !isBusyForPhoneRoute {
      phoneRouteAskedAt = .distantPast
      defaults.set(key, forKey: Self.seenRouteKey)
      path.removeAll()
      showPhoneRoute()
      return
    }
    isOfferingPhoneRoute = isOfferingPhoneRoute && phone.asksAboutSend
    let isHidden = defaults.object(forKey: Self.hiddenRouteKey) as? Int64 == key
    if defaults.object(forKey: Self.seenRouteKey) as? Int64 != key {
      defaults.set(key, forKey: Self.seenRouteKey)
      phoneRouteAwaitsMap = false
      if phone.routeState.isAutomatic == true {
        automaticPhoneRouteArrived()
      } else if isFreeForPhoneRoute {
        showPhoneRoute()
        WristTaps.play(.notification)
      } else if phone.asksAboutSend {
        isOfferingPhoneRoute = true
        WristTaps.play(.notification)
      }
    } else if !isHidden, !isShowingPhoneRoute, isFreeForPhoneRoute {
      showPhoneRoute()
    }
  }

  /// Sent by the iPhone's switch under a screen over the map: there when the user is back on the map.
  private var phoneRouteAwaitsMap = false

  /// Back on the map from a screen over it.
  func mapInView() {
    if phoneRouteAwaitsMap {
      automaticPhoneRouteArrived()
    }
  }

  /// Sent by the iPhone's switch "Show on watch": never a question nor a tap. Nothing the user does on the watch is
  /// touched: then the route is in the menu only, also after that ends. As automaticArrival on Wear OS.
  private func automaticPhoneRouteArrived() {
    isOfferingPhoneRoute = false
    phoneRouteAwaitsMap = false
    // Its iPhone silent for an hour: in the menu.
    guard phone.isSendCurrent else { return }
    if isBusyForPhoneRoute {
      putOffPhoneRoute()
    } else if isMapInView {
      showPhoneRoute()
    } else {
      phoneRouteAwaitsMap = true
    }
  }

  /// A recording with the phone's route on its map already goes on with it.
  private var isBusyForPhoneRoute: Bool {
    navigator.phase != .idle || navigator.isBuilding || (navigator.activity != nil && !isShowingPhoneRoute) ||
      hasDirection || draft.isOpen || map.isPicking
  }

  /// No screen, sheet or summary over the map.
  var isMapInView: Bool {
    navigator.arrival == nil && path.isEmpty && placeDetails == nil && !isPlaceDialOpen
  }

  /// The watch's own navigation or workout ends as by its Stop (its summary saved and shown), then the phone's.
  func acceptPhoneRoute() {
    isOfferingPhoneRoute = false
    if navigator.phase != .idle || navigator.activity != nil {
      navigator.stop()
    }
    showPhoneRoute()
  }

  /// Not now: reachable from the menu until the phone ends it, not shown again by itself.
  func declinePhoneRoute() {
    isOfferingPhoneRoute = false
    putOffPhoneRoute()
  }

  /// Nothing the user does is dropped for the phone's route: no workout (a free recording keeps the phase idle), no
  /// route of the watch, no direction to a point, no screen or sheet over the map.
  private var isFreeForPhoneRoute: Bool {
    navigator.phase == .idle && navigator.activity == nil && !hasDirection && isMapInView && !draft.isOpen &&
      phone.isSendCurrent
  }

  /// Hidden by the user, on the watch only: the phone keeps it, without its Live Activity.
  func hidePhoneRoute() {
    putOffPhoneRoute()
    phone.routeState.navigationId.map(phone.tellHidden)
  }

  /// Not shown again by itself while it lasts.
  private func putOffPhoneRoute() {
    isPhoneRouteTaken = false
    phoneRouteAwaitsMap = false
    let key = phone.routeState.navigationKey
    if key != 0 {
      UserDefaults.standard.set(key, forKey: Self.hiddenRouteKey)
    }
  }

  /// The iPhone could not be reached to stop its navigation: it goes on there, hidden on the watch only.
  @Published var isPhoneStopUnreachable = false

  /// Hidden here at once, and stopped on the phone as by its own Stop.
  func stopPhoneNavigation() {
    putOffPhoneRoute()
    guard let id = phone.routeState.navigationId else { return }
    Task {
      do {
        try await phone.stopNavigation(id)
      } catch {
        phone.tellHidden(id)
        // A slow answer from an iPhone that did stop: nothing to tell.
        isPhoneStopUnreachable = phone.tellsStopUnreachable(id)
      }
    }
  }

  /// The phone's route as the watch's own, guided by the watch, as a track is followed.
  /// One tap: started once built (wearos F28), entered where the user is on the line the iPhone navigates; its numbers
  /// stay until the watch's own navigation starts, also when the iPhone is lost (the watch's own GPS along the same
  /// route, a walk or a ride by its kind).
  func followPhoneRoute() {
    guard let polyline = phone.routeState.polyline else { return }
    let id = phone.routeState.navigationId
    let leavePhone = { [weak self] in
      guard let self, isPhoneRouteTaken else { return }
      isPhoneRouteTaken = false
      id.map(phone.tellHidden)
    }
    navigator.onNextStart = leavePhone
    // Also when the iPhone is lost: what it had left last is searched forward from.
    navigator.takeOver(phoneRoute: polyline, name: L("watch_route_from_iphone"), type: phone.routeState.watchType,
                       metersLeft: phone.details?.remainingDistance?.meters, from: map.myLocation)
    if !navigator.isBuilding {
      navigator.onNextStart = nil
      leavePhone()
    }
  }

  /// By the menus' row, back to the map.
  func goOnWithWatch() {
    path.removeAll()
    followPhoneRoute()
  }

  /// Runs a request to the phone; failures are logged, the lists show what was received.
  func perform(_ request: () async throws -> Void) async {
    do {
      try await request()
    } catch {
      Logger(subsystem: "app.organicmaps.watch", category: "phone").warning("Request failed: \(error)")
    }
  }

  /// The world maps, drawn where there are no maps and when zoomed out: the coastlines (land and sea) and
  /// the world map (borders, cities, big rivers and lakes); without them the map there is only its
  /// background. The phone has them in the app; the watch always needs them: they come with any map
  /// downloaded, updated or sent by the iPhone, and "Update All" offers them whenever they are missing.
  static let worldMaps = ["WorldCoasts", "World"]

  private var missingWorldMaps: [String] {
    Self.worldMaps.filter { id in !hasMap(id) && downloader.states[id] == nil }
  }

  private func downloadWorldMapsIfMissing() {
    missingWorldMaps.forEach { downloader.download($0) }
  }

  /// What the phone's "Update All" downloads: the maps older than the downloadable ones and the terrain of
  /// the maps that is missing or older, not being downloaded already.
  struct MapUpdates {
    var maps: [String] = []
    var terrain: [WatchTerrainBlock] = []
    var sizeBytes: Int64 = 0

    var isEmpty: Bool { maps.isEmpty && terrain.isEmpty }
  }

  /// What mapUpdates() looks at, to ask again when it changes. Not their counts: a map updated leaves as many maps and
  /// versions as there were.
  var mapUpdatesKey: [AnyHashable] {
    [Set(downloader.states.keys), library.maps.map(\.id), map.terrainChanges, mapVersions, brokenMaps, catalogVersion]
  }

  func mapUpdates() async -> MapUpdates {
    var updates = MapUpdates()
    var ids = library.maps.filter { isOutdated($0.id) && downloader.states[$0.id] == nil }.map(\.id)
    ids += missingWorldMaps
    for id in ids {
      updates.maps.append(id)
      updates.sizeBytes += await downloader.map(id: id)?.sizeBytes ?? 0
    }
    updates.terrain = await missingTerrain(of: library.maps.map(\.id)).filter {
      downloader.states[MapDownloader.terrainId($0)] == nil
    }
    updates.sizeBytes += updates.terrain.reduce(0) { $0 + $1.sizeBytes }
    return updates
  }

  /// A newer version of the map, with the world maps when they are missing.
  func update(map id: String) {
    downloadWorldMapsIfMissing()
    downloader.download(id)
  }

  func update(_ updates: MapUpdates) {
    updates.maps.forEach { downloader.download($0) }
    downloader.download(terrain: updates.terrain)
  }

  /// The terrain blocks of the maps that are not on the watch.
  func missingTerrain(of mapIds: [String]) async -> [WatchTerrainBlock] {
    await downloader.terrainBlocks(of: mapIds).filter {
      !FileManager.default.fileExists(atPath: WatchLibrary.terrainDirectory.appendingPathComponent($0.localPath).path)
    }
  }

  /// A usable map on the watch: a damaged one is downloaded as a missing one.
  func hasMap(_ id: String) -> Bool {
    library.maps.contains { $0.id == id } && !brokenMaps.contains(id)
  }

  func isDamaged(_ id: String) -> Bool {
    brokenMaps.contains(id)
  }

  /// A damaged map downloaded afresh, with the world maps it lacks: the new file replaces it once whole
  /// (installMap), so a failed download leaves it listed as damaged.
  func downloadAgain(_ map: WatchLibrary.LocalMap) {
    update(map: map.id)
  }

  /// A map on the watch older than the downloadable one.
  func isOutdated(_ id: String) -> Bool {
    guard catalogVersion > 0, let version = mapVersions[id] else { return false }
    return version < catalogVersion
  }

  func requestMaps(_ maps: [WatchPhoneMap]) async throws {
    library.rememberNames(of: maps)
    try await phone.sendMaps(maps.map(\.id))
    pendingMaps.formUnion(maps.map(\.id))
  }

  func requestCollection(_ id: UInt64) async throws {
    pendingCollections.insert(id)
    do {
      if let bookmarks = try await phone.sendBookmarkCategory(id) {
        pendingCollections.remove(id)
        library.add(bookmarks)
      }
    } catch {
      pendingCollections.remove(id)
      throw error
    }
  }

  /// Deletes the map with the terrain no other map on the watch needs.
  func deleteMap(_ map: WatchLibrary.LocalMap) {
    self.map.deleteMap(map.url) { [weak self] in self?.library.reloadMaps() }
    let others = library.maps.map(\.id).filter { $0 != map.id }
    Task {
      let kept = await Set(downloader.terrainBlocks(of: others).map(\.blockId))
      let blocks = await downloader.terrainBlocks(of: [map.id]).filter { !kept.contains($0.blockId) }
      if !blocks.isEmpty {
        self.map.deleteTerrain(blocks)
      }
    }
  }

  /// A long tap, as the phone's map selects by a tap: a point of the planned route; zoomed out, the maps of
  /// the country; a trail drawn under the finger, shown on the map with a card to follow it (several under
  /// the finger are flipped through); otherwise the named object nearest within the fingertip. On nothing,
  /// the selection is cleared.
  /// What is chosen comes to the screen's middle smoothly.
  func select(atScreenPoint point: CGPoint) async {
    guard mayMapTapOpenCard else { return }
    if draft.isOpen {
      await draft.pick(atScreenPoint: point)
      return
    }
    if map.isOnDirectionMark(point), let target = map.direction.shown {
      selectDirection(to: target)
      if map.direction.isTargetSeen {
        map.slide(to: target.coordinate)
      }
      return
    }
    guard let tap = await map.tap(atScreenPoint: point) else { return }
    pin = nil
    shownLines = nil
    // A point of the route being planned, as the phone selects its route marks: to remove it.
    if let point = navigator.routePoint(near: tap.coordinate, radiusMeters: tap.radiusMeters) {
      trailPreview = nil
      selection = SelectedPlace(point)
      map.slide(to: point.stop.coordinate)
      return
    }
    // Zoomed out, where the maps of countries are seen as regions, it opens the maps of the country.
    let countryMapsZoom = 10.0
    if map.zoom < countryMapsZoom {
      if let map = await downloader.map(at: tap.coordinate), let country = await downloader.country(of: map.nodeId) {
        trailPreview = nil
        path = [.download(country.nodeId)]
      }
      return
    }
    // What is nearer to the finger: a trail drawn under it rather than a label beside it.
    let found = await navigator.trails(near: tap.coordinate, radiusMeters: tap.radiusMeters)
      .filter { map.showsTrails(of: $0.kind) }
    if let place = tap.place, found.first.map({ tap.placeDistanceMeters <= $0.distanceMeters }) ?? true {
      trailPreview = nil
      selection = SelectedPlace(name: place.name.isEmpty ? nil : place.name, coordinate: place.coordinate, place: place,
                                isLongTapped: true)
      map.slide(to: place.coordinate)
      return
    }
    selection = nil
    if found.isEmpty {
      trailPreview = nil
      pin = tap.coordinate
      selection = SelectedPlace(name: nil, coordinate: tap.coordinate, isLongTapped: true)
      map.slide(to: tap.coordinate)
    } else {
      trailPreview = TrailPreview(trails: found, entry: tap.coordinate)
      // Where the finger was on the trail.
      map.slide(to: tap.coordinate)
    }
  }

  /// A tap: a point of the planned route there is selected, as by a long tap; otherwise a pin is dropped
  /// right there, the map staying as it is, on the object when the finger is right on its icon or label and
  /// on the point otherwise. Any point can be chosen so, on a street or between the trails; another tap
  /// moves the pin.
  func dropPin(atScreenPoint point: CGPoint) async {
    guard mayMapTapOpenCard else { return }
    if draft.isOpen {
      await draft.tap(atScreenPoint: point)
      return
    }
    if map.isOnDirectionMark(point), let target = map.direction.shown {
      selectDirection(to: target)
      return
    }
    if let way = await map.otherWay(atScreenPoint: point) {
      chooseOtherWay(way)
      return
    }
    guard let tap = await map.tap(atScreenPoint: point) else { return }
    let place = tap.touchedPlace
    shownLines = nil
    trailPreview = nil
    if let point = navigator.routePoint(near: tap.coordinate, radiusMeters: tap.radiusMeters) {
      pin = nil
      selection = SelectedPlace(point)
      return
    }
    if let place {
      pin = place.coordinate
      selection = SelectedPlace(name: place.name.isEmpty ? nil : place.name, coordinate: place.coordinate,
                                place: place)
    } else {
      pin = tap.coordinate
      selection = SelectedPlace(name: nil, coordinate: tap.coordinate)
    }
  }

  /// The card of the point the direction to which is shown, to clear it.
  private func selectDirection(to target: WatchMapBookmark) {
    pin = nil
    shownLines = nil
    trailPreview = nil
    selection = SelectedPlace(name: target.name.isEmpty ? nil : target.name, coordinate: target.coordinate,
                              isDirection: true)
  }

  /// Choosing a point under the mark in the middle of the map; after a long tap, from what it selected.
  func startPicking() {
    let start = selection.flatMap { $0.isLongTapped ? $0.coordinate : nil }
    path.removeAll()
    // A trail or a way shown stays: the cross goes back to it.
    selection = nil
    map.startPicking(at: start)
  }

  /// The point under the mark: its card, as of any place; of a stop of the route, to take it out; of the direction's
  /// point, to clear it. The next one of a route by points, accepted.
  func takePicked() {
    guard let picked = map.pick.picked else { return }
    map.finishPicking()
    if draft.isOpen {
      draft.put(at: picked.coordinate, name: picked.kind == .point ? "" : Self.title(of: picked))
      draft.accept()
      return
    }
    // Not one passed since it was told.
    if picked.kind == .stop, navigator.canRemoveStop,
       let point = navigator.routePoint(near: picked.coordinate, radiusMeters: 1), point.kind == .stop {
      pin = nil
      selection = SelectedPlace(point)
      return
    }
    if picked.kind == .direction, let target = map.direction.shown {
      selectDirection(to: target)
      return
    }
    // An object keeps its icon with a halo; the rest is told by the pin.
    pin = picked.kind == .place ? nil : picked.coordinate
    selection = SelectedPlace(name: picked.kind == .point ? nil : Self.title(of: picked), coordinate: picked.coordinate,
                              place: picked.place)
  }

  /// What is under the mark, in words.
  static func title(of picked: WatchPicked?) -> String {
    guard let picked, picked.name.isEmpty else { return picked?.name ?? L("core_placepage_unknown_place") }
    switch picked.kind {
    case .junction: return L("watch_junction")
    case .direction: return L("watch_direction")
    default: return L("core_placepage_unknown_place")
    }
  }

  /// The trail shown on the map after a tap on it, as the phone's place page of a route.
  @Published var trailPreview: TrailPreview? {
    didSet {
      previewElevation = nil
      updateHighlight()
      guard let trail = trailPreview?.trail else { return }
      Task {
        let elevation = await navigator.elevation(of: trail, entry: trailPreview?.entry)
        if trailPreview?.trail === trail {
          previewElevation = elevation
        }
      }
    }
  }

  @Published private(set) var previewElevation: WatchElevation?
  /// The trail whose route is being planned, shown until the route is drawn.
  private var plannedTrail: WatchTrail? {
    didSet { updateHighlight() }
  }

  /// A navigation's way shown on the map, highlighted until a tap there or "Hide".
  private var shownLines: (lines: [WatchPolyline], argb: UInt32)? {
    didSet {
      if shownLines == nil {
        wayPreview = nil
      }
      updateHighlight()
    }
  }

  @Published private(set) var wayPreview: WayPreview?

  /// A trail, a way of a past workout or points of a route looked at before what the user goes on to: not shown again
  /// after it.
  func dropShown() {
    draft.drop()
    dropPreviews()
  }

  /// The points stay: the route planned of them only changes.
  func dropPreviews() {
    trailPreview = nil
    if wayPreview != nil {
      hideShownWay()
    }
  }

  func hideShownWay() {
    shownLines = nil
  }

  /// The way of the workout on the map with its card, as a tapped trail.
  func show(_ summary: WorkoutSummary) {
    show(summary.track)
    wayPreview = WayPreview(summary: summary)
  }

  /// Guidance along the way shown, by the workout's way of travel, from its end nearer to the user.
  func followShownWay() {
    guard let preview = wayPreview else { return }
    let track = WatchBookmarks.Track(name: preview.name, color: 0xFFFF_9800, parts: [preview.summary.track])
    hideShownWay()
    follow(track, type: preview.followedType)
  }

  /// The link to share the user's position, as the phone's "Share my location".
  var myLocationShareURL: URL? {
    map.myLocation.flatMap {
      URL(string: MWMWatchMap.shareURL(at: $0.coordinate, zoom: map.zoom, name: L("core_my_position")))
    }
  }

  /// Plans a route there, as the phone's "Route to": from the chosen start or the user's position, by the
  /// way of travel of the last route unless given, in the route planning.
  func route(to name: String, latitude: Double, longitude: Double, type: WatchRouteType? = nil) {
    navigator.changeDestination(to: Navigator.Destination(name: name,
                                                          coordinate: CLLocationCoordinate2D(latitude: latitude,
                                                                                             longitude: longitude),
                                                          type: type ?? navigator.destination?.type
                                                            ?? navigator.preferredType))
    dropShown()
    closePlace()
  }

  /// The direction to a point is shown (PointDirection).
  @Published private(set) var hasDirection = false
  /// The point is reached, for a few seconds.
  @Published private(set) var isPointReached = false
  private var pointReachedTask: Task<Void, Never>?

  /// The name is empty for a point told by its coordinates.
  func showDirection(to name: String, latitude: Double, longitude: Double) {
    dropShown()
    closePlace()
    forgetPointReached()
    isPhoneRouteTaken = false
    map.setDirection(to: CLLocationCoordinate2D(latitude: latitude, longitude: longitude), name: name)
    hasDirection = true
    // From where the user is.
    map.showMyPosition()
  }

  /// From the menu, asked about or not.
  func skipStop() {
    path.removeAll()
    navigator.skipStop()
  }

  /// By the menus or by its point's card, back to the map.
  func clearDirection() {
    path.removeAll()
    dropDirection()
  }

  private func dropDirection() {
    guard hasDirection else { return }
    forgetPointReached()
    map.setDirection(to: nil)
    hasDirection = false
  }

  private func forgetPointReached() {
    pointReachedTask?.cancel()
    isPointReached = false
  }

  /// Told once with one tap; the direction stays until it is cleared.
  private func tellPointReached() {
    WristTaps.play(.success)
    isPointReached = true
    pointReachedTask?.cancel()
    pointReachedTask = Task { [weak self] in
      try? await Task.sleep(for: .seconds(6))
      guard !Task.isCancelled else { return }
      self?.isPointReached = false
    }
  }

  /// The route is planned on the map, as the phone keeps its map with the planning under it; the route's
  /// card opens its overview. After its change: that tells whether it was made on the map (Navigator.showsWhole).
  func closePlace() {
    selection = nil
    placeDetails = nil
    isPlaceDialOpen = false
    path.removeAll()
  }

  /// The round trips found, kept to compare until another search, another way of travel or the start of one.
  struct FoundLoops {
    let loops: [WatchLoop]
    let start: CLLocationCoordinate2D
    /// The points chosen: the start, nil for the user's position, and what they go towards.
    let chosenStart: WatchRoutePoint?
    let towards: WatchRoutePoint?
    let type: WatchRouteType
    /// Planned last.
    var chosen: WatchLoop?
  }

  @Published var foundLoops: FoundLoops?

  /// One of the round trips found, planned as a route through its points back to its start: from the user, or from the
  /// point it was found from, the way there being the approach.
  func follow(_ loop: WatchLoop, of found: FoundLoops) {
    let name = L("watch_loop_title")
    let start = found.start
    let isUser = found.chosenStart == nil && map.myLocation.map {
      $0.distance(from: CLLocation(latitude: start.latitude, longitude: start.longitude)) < 1
    } == true
    // Without a name, by its coordinates, as the other points of a route.
    let startName = found.chosenStart.map { $0.name.isEmpty ? Self.coordinatesText(start) : $0.name } ?? name
    navigator.setStart(isUser ? nil : Navigator.Stop(name: startName, coordinate: start))
    // Called by the street or the town there, as a stop chosen on the map is called by its place.
    let stops = zip(loop.waypoints, loop.waypointNames).map { point, name in
      Navigator.Stop(name: name, coordinate: point.coordinate)
    }
    navigator.build(to: Navigator.Destination(name: name, coordinate: start, type: found.type),
                    from: isUser ? map.myLocation : CLLocation(latitude: start.latitude, longitude: start.longitude),
                    stops: stops, loop: loop)
    // Its card is the one on the map.
    dropShown()
    selection = nil
    path.append(.routeOverview)
  }

  func showWholeRoute() {
    path.removeAll()
    map.showWholeRoute()
  }

  /// Plans a route from there, as the phone's "Route from": to the finish chosen next on the map.
  func route(from name: String, latitude: Double, longitude: Double) {
    navigator.setStart(Navigator.Stop(name: name, coordinate: CLLocationCoordinate2D(latitude: latitude,
                                                                                     longitude: longitude)))
    dropShown()
    closePlace()
  }

  /// Adds the point to the route on its way, as the phone's "Add stop".
  func addStop(name: String, latitude: Double, longitude: Double) {
    navigator.addStop(name: name, coordinate: CLLocationCoordinate2D(latitude: latitude, longitude: longitude))
    dropPreviews()
    closePlace()
  }

  func findTrails() async {
    trails = nil
    let center = map.myLocation?.coordinate ?? map.center
    trails = await navigator.trails(near: center)
  }

  /// Highlights in its color the trail with the card or being planned, otherwise the way shown, if any.
  private func updateHighlight() {
    let trail = trailPreview?.trail ?? plannedTrail
    guard let trail else {
      map.highlight(trail: shownLines?.lines ?? [], argb: shownLines?.argb ?? 0)
      return
    }
    Task {
      let lines = await navigator.lines(of: trail)
      // Another one may be highlighted by now.
      guard (trailPreview?.trail ?? plannedTrail) === trail else { return }
      map.highlight(trail: lines, argb: trail.argb)
    }
  }

  /// A trail of the list on the map with its card, as one tapped there.
  func open(_ trail: WatchTrail) {
    closePlace()
    pin = nil
    shownLines = nil
    trailPreview = TrailPreview(trails: [trail])
    showWhole(trail)
  }

  /// The trail with the card on the screen from end to end.
  func showWhole(_ trail: WatchTrail) {
    path.removeAll()
    Task {
      let lines = await navigator.lines(of: trail)
      // Not over what was opened meanwhile.
      guard !lines.isEmpty, trailPreview?.trail === trail else { return }
      showOnMap(lines.flatMap(\.latLons))
    }
  }

  /// What the trail's main button does, as the first of a place's (wearable::screen::GetPlaceActions); nil while the
  /// route is followed.
  var trailAction: WatchPlaceAction? {
    guard navigator.canChangeRoute else { return nil }
    return wantedAction ?? .routeTo
  }

  /// "To here" of a trail, a place on the map: to its point nearest to where the way comes from. On it already, that is
  /// told and nothing changes.
  func route(to trail: WatchTrail) {
    path.removeAll()
    let isEnd = wantedAction != nil, isOfLoop = navigator.wantedEnd?.isOfLoop == true
    Task {
      let point = await navigator.point(of: trail, from: navigator.wayFrom ?? map.center)
      // Its card closed or another's meanwhile.
      guard let point, trailPreview?.trail === trail, navigator.changeDestination(to: trail, at: point) else { return }
      isEnd ? dropPreviews() : dropShown()
      closePlace()
      if isOfLoop {
        path = [.loop]
      } else if navigator.phase == .building {
        plannedTrail = trail
      }
    }
  }

  /// Guidance along the trail from its end nearer to the user, in its direction or reversed.
  /// From the tapped point of the trail when it was picked on the map, as on the phone.
  func follow(_ trail: WatchTrail, type: WatchRouteType, reverse: Bool) {
    // The map and the progress of planning at once.
    let entry = trailPreview?.trail === trail ? trailPreview?.entry : nil
    draft.drop()
    path.removeAll()
    // Without a position the planning fails at once: the trail stays shown.
    if map.myLocation != nil {
      trailPreview = nil
    }
    navigator.follow(trail: trail, type: type, from: map.myLocation, entry: entry, reverse: reverse)
    if navigator.phase == .building {
      plannedTrail = trail
    }
  }

  /// From its end nearer to the user, as a trail; the other way by the overview's reverse button.
  func follow(_ track: WatchBookmarks.Track, type: WatchRouteType) {
    draft.drop()
    path.removeAll()
    var parts = track.parts
    if let location = map.myLocation, let first = parts.first?.latLons.first, let last = parts.last?.latLons.last {
      let toFirst = location.distance(from: CLLocation(latitude: first.0, longitude: first.1))
      let toLast = location.distance(from: CLLocation(latitude: last.0, longitude: last.1))
      if toLast < toFirst {
        parts = track.reversedParts
      }
    }
    navigator.follow(track: parts, name: track.name, type: type, from: map.myLocation)
  }

  /// Closes the screens and shows the points on the map.
  /// The way of a navigation, highlighted as a selected track.
  func show(_ track: WatchPolyline) {
    // The phone's color of recorded tracks.
    shownLines = ([track], 0xFFFF_9800)
    showOnMap(track.latLons)
  }

  func showOnMap(_ latLons: [(Double, Double)]) {
    path.removeAll()
    if latLons.count == 1 {
      map.show(CLLocationCoordinate2D(latitude: latLons[0].0, longitude: latLons[0].1))
    } else {
      map.show(latLons)
    }
  }
}
