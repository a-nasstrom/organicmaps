import Combine
import CoreLocation
import CoreMotion
import os
import SwiftUI
import WatchKit

/// The loaded map with its country maps, for routing.
struct WatchMapCore {
  let map: MWMWatchMap
  let countryIds: [String]
  /// Data versions of the registered maps, by file name.
  let versions: [String: Int64]
}

/// Map state of the watch app. Frames are drawn on a serial queue; at most one job runs at a time and
/// tiles missing in a frame are rendered one by one, each followed by a new frame.
@MainActor
final class MapModel: NSObject, ObservableObject {
  private enum Constants {
    static let defaultZoom = 15.0
    static let myPositionZoom = 16.0
    static let navigationZoom = 17.0
    static let latitudeKey = "WatchMapLatitude"
    static let longitudeKey = "WatchMapLongitude"
    static let zoomKey = "WatchMapZoom"
    static let hikingTrailsKey = "WatchTrailsHiking"
    static let cyclingTrailsKey = "WatchTrailsCycling"
    static let outdoorsKey = "WatchMapOutdoors"
    static let terrainKey = "WatchMapTerrain"
    static let subwayKey = "WatchMapSubway"
    static let zoomButtonsKey = "WatchZoomButtons"
    static let buildings3dKey = "WatchBuildings3d"
    static let largeFontKey = "WatchLargeFont"
    static let namePlacementKey = "WatchNamePlacement"
    static let transliterationKey = "WatchTransliteration"
    static let autoZoomKey = "WatchAutoZoom"
    static let compassKey = "WatchCompass"
    static let gpsModeKey = "WatchGpsMode"
    /// Auto zoom: the zoom at walking pace and below, one less per doubling of the speed.
    static let autoZoomMax = 17.0
    static let autoZoomMin = 14.0
    static let autoZoomBaseSpeed = 2.5
    /// Courses are noisy at walking pace when standing still.
    static let minCourseSpeed = 0.7
    /// A course from the positions tells nothing after this long without a new one.
    static let derivedMotionLifetime: TimeInterval = 20
    /// On a bright screen the position, the map's turn and the arrow glide to their new values rather than jump:
    /// the share left after a second falls as e^(-t/τ) (our choice: the position within a second, a turn within
    /// some 0.4 s), the frames as often as while dragging. Farther jumps than this are a position fixed anew.
    static let positionSmoothingSeconds = 0.3
    static let turnSmoothingSeconds = 0.12
    static let smoothingStep: TimeInterval = 1.0 / 30
    static let smoothingMaxJumpMeters = 300.0
    static let appearanceKey = "WatchMapAppearance"
    /// How often the automatic appearance checks the sun.
    static let appearanceCheckInterval: TimeInterval = 60
    /// Frames composed while dragging, as the shifted last frame follows the finger in between.
    static let dragFrameInterval: TimeInterval = 1.0 / 15
    /// After the labels last moved with the map, as MWMWatchMap places them again.
    static let labelsDelay: TimeInterval = 0.2
    static let tilesBatchSeconds: TimeInterval = 0.1
  }

  /// Light or dark map, as the phone's appearance setting; automatic follows the sun at the user's place.
  enum Appearance: String, CaseIterable {
    case auto
    case light
    case dark
  }

  /// The core map, used only on the render queue.
  private final class Core: @unchecked Sendable {
    var map: MWMWatchMap?
  }

  @Published private(set) var frame: CGImage?
  /// Points the frame is drawn moved by: the drag since it was requested.
  @Published private(set) var frameOffset = CGSize.zero
  /// The zoom the frame was drawn at: the crown's turns scale it until a new frame comes.
  @Published private(set) var frameZoom = 0.0
  /// Where the map's center is in the frame, as a share of its size: the scaling's anchor.
  @Published private(set) var frameAnchor = UnitPoint.center

  /// How much the frame is scaled to the zoom now.
  var frameScale: CGFloat {
    frame == nil ? 1 : CGFloat(pow(2, zoom - frameZoom))
  }

  @Published private(set) var hasMaps = true
  @Published private(set) var isFollowing = false {
    didSet {
      if !isFollowing {
        isHeadingUp = false
      }
    }
  }

  /// Outside navigation the map turns along the compass around the user, by the position button's second tap;
  /// the navigation turns it by itself. Moving the map ends it.
  @Published private(set) var isHeadingUp = false

  /// The compass turns the arrow of the position and, when asked, the map. Off, the arrow follows the movement
  /// only: the compass and the frames of the wrist's turns are spared.
  @Published var usesCompass: Bool {
    didSet {
      UserDefaults.standard.set(usesCompass, forKey: Constants.compassKey)
      if !usesCompass {
        isHeadingUp = false
      }
      updatePower()
      requestRender()
    }
  }

  /// The position button: back to the position, then the map along the compass and back north up.
  /// Navigating, the map turns north up and back along the way.
  func tapPositionButton() {
    guard isFollowing, usesCompass else {
      showMyPosition()
      return
    }
    if isNavigating {
      isNorthUpNavigating.toggle()
    } else {
      isHeadingUp.toggle()
    }
    updateMapHeading(force: true)
    moveShown()
    requestRender()
  }

  /// Navigating with the map north up, as asked by the compass; until the next navigation.
  @Published private(set) var isNorthUpNavigating = false

  /// Where the north is from the watch, degrees clockwise, for the needle of the position button: by the compass,
  /// as a compass shows it, whichever way the map is turned; without one, the map's north.
  var northOnScreen: Double {
    -(heading ?? navigationView.heading)
  }

  /// Hiking and cycling routes of the map data drawn over their roads.
  @Published var showsHikingTrails: Bool {
    didSet { trailsDidChange() }
  }

  @Published var showsCyclingTrails: Bool {
    didSet { trailsDidChange() }
  }

  /// The outdoors style, as on the phone.
  @Published var isOutdoors: Bool {
    didSet { styleDidChange() }
  }

  @Published var appearance: Appearance {
    didSet { styleDidChange() }
  }

  // MARK: - Settings, as on the phone

  /// The "+" and "-" buttons on the map.
  @Published var showsZoomButtons: Bool {
    didSet { UserDefaults.standard.set(showsZoomButtons, forKey: Constants.zoomButtonsKey) }
  }

  @Published var buildings3d: Bool {
    didSet {
      UserDefaults.standard.set(buildings3d, forKey: Constants.buildings3dKey)
      let enabled = buildings3d, core = core
      queue.async { core.map?.setBuildings3d(enabled) }
      requestRender()
    }
  }

  @Published var largeFont: Bool {
    didSet {
      UserDefaults.standard.set(largeFont, forKey: Constants.largeFontKey)
      let large = largeFont, core = core
      queue.async { core.map?.setLargeFont(large) }
      requestRender()
    }
  }

  @Published var namePlacement: WatchNamePlacement {
    didSet {
      UserDefaults.standard.set(namePlacement.rawValue, forKey: Constants.namePlacementKey)
      let placement = namePlacement, core = core
      queue.async { core.map?.setNamePlacement(placement) }
      requestRender()
    }
  }

  @Published var transliteration: Bool {
    didSet {
      UserDefaults.standard.set(transliteration, forKey: Constants.transliterationKey)
      MWMWatchMap.setTransliteration(transliteration)
      invalidateTiles()
    }
  }

  @Published var imperialUnits: Bool {
    didSet {
      UserDefaults.standard.set(imperialUnits, forKey: Self.imperialUnitsKey)
      MWMWatchMap.setImperialUnits(imperialUnits)
      invalidateTiles()
    }
  }

  /// Zooms out when moving faster while navigating.
  @Published var autoZoom: Bool {
    didSet { UserDefaults.standard.set(autoZoom, forKey: Constants.autoZoomKey) }
  }

  /// The positions' accuracy for navigation and recording.
  @Published var gpsMode: WatchGpsMode {
    didSet {
      UserDefaults.standard.set(gpsMode.rawValue, forKey: Constants.gpsModeKey)
      powerState.gpsMode = gpsMode
      updatePower()
    }
  }

  nonisolated static let imperialUnitsKey = "WatchImperialUnits"
  /// Feet and miles, by default as the watch's region.
  nonisolated static var isImperial: Bool {
    UserDefaults.standard.object(forKey: imperialUnitsKey) as? Bool ?? (Locale.current.measurementSystem != .metric)
  }

  private func invalidateTiles() {
    let core = core
    queue.async { core.map?.invalidateTiles() }
    requestRender()
  }

  /// The phone's subway layer: rail lines and their stations.
  @Published var showsSubway: Bool {
    didSet {
      UserDefaults.standard.set(showsSubway, forKey: Constants.subwayKey)
      let visible = showsSubway, core = core
      queue.async { core.map?.setSubway(visible: visible) }
      requestRender()
    }
  }

  /// Grows when terrain files are installed or deleted.
  @Published private(set) var terrainChanges = 0
  /// Contour lines and hill shading from the terrain files, as the phone's terrain layer.
  @Published var showsTerrain: Bool {
    didSet {
      UserDefaults.standard.set(showsTerrain, forKey: Constants.terrainKey)
      let visible = showsTerrain, core = core
      queue.async { core.map?.setTerrain(visible: visible) }
      requestRender()
    }
  }

  @Published var zoom: Double {
    didSet {
      if zoom != oldValue {
        lastZoomChange = ProcessInfo.processInfo.systemUptime
        cameraMoves.send()
        requestRender()
        saveState()
      }
    }
  }

  let scale = WKInterfaceDevice.current().screenScale

  private(set) var center: CLLocationCoordinate2D {
    didSet { cameraMoves.send() }
  }

  /// The center or the zoom changed.
  let cameraMoves = PassthroughSubject<Void, Never>()
  private var hasSavedCenter: Bool
  private var sizePx: CGSize = .zero
  private(set) var myLocation: CLLocation?
  private var collectionTracks = [WatchMapTrack]()
  private var collectionBookmarks = [WatchMapBookmark]()
  private var highlightedTrail = [WatchMapTrack]()
  private var selectionMark: WatchMapBookmark?
  private var stopMarks = [WatchMapBookmark]()
  var onLocation: ((CLLocation) -> Void)?
  var onMapsChanged: ((WatchMapCore) -> Void)?
  private var isNavigating = false
  /// The compass direction in degrees clockwise from the north, when the watch has a compass. Published for the
  /// needle of the position button.
  @Published private var heading: CLLocationDirection?
  private var derivedMotion: (course: Double, speed: Double, time: Date)?
  private var motionAnchor: CLLocation?
  /// The style the core map has: outdoors and dark.
  private var appliedStyle: (outdoors: Bool, dark: Bool)?
  /// The map is drawn in its dark style now: the controls over it follow.
  @Published private(set) var isDarkMap = false
  private var lastAppearanceCheck = Date.distantPast

  private let queue = DispatchQueue(label: "app.organicmaps.watch.render", qos: .userInitiated)
  private let core = Core()
  /// Set on the main thread once the core is loaded, for its pure methods.
  private var map: MWMWatchMap?
  private var isRendering = false
  private var needsRender = false
  private let locationManager = CLLocationManager()
  fileprivate let power = WatchPower()
  fileprivate let motion = CMMotionActivityManager()
  fileprivate var powerState = WatchPowerState(isVisible: true, isAlwaysOn: false, isMapShown: true, isActive: false,
                                               isStationary: false, isLowPower: false, thermal: .nominal,
                                               gpsMode: .auto)
  fileprivate var powerPlan = WatchPowerPlan()
  fileprivate var isLocationRunning = false
  fileprivate var isHeadingRunning = false
  fileprivate var isMotionRunning = false
  fileprivate var restCheck: Task<Void, Never>?
  private let memoryPressure = DispatchSource.makeMemoryPressureSource(eventMask: [.warning, .critical], queue: .main)
  private var lastFrameTime: TimeInterval = 0
  private var labelsRender: Task<Void, Never>?
  private var isDragging = false
  private var lastZoomChange: TimeInterval = 0
  private var delayedRender: Task<Void, Never>?
  private var subscriptions = Set<AnyCancellable>()
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "map")

  override init() {
    let defaults = UserDefaults.standard
    hasSavedCenter = defaults.object(forKey: Constants.latitudeKey) != nil
    center = CLLocationCoordinate2D(latitude: defaults.double(forKey: Constants.latitudeKey),
                                    longitude: defaults.double(forKey: Constants.longitudeKey))
    zoom = defaults.object(forKey: Constants.zoomKey) == nil ? Constants.defaultZoom
      : defaults.double(forKey: Constants.zoomKey)
    showsHikingTrails = defaults.bool(forKey: Constants.hikingTrailsKey)
    showsCyclingTrails = defaults.bool(forKey: Constants.cyclingTrailsKey)
    isOutdoors = defaults.bool(forKey: Constants.outdoorsKey)
    appearance = defaults.string(forKey: Constants.appearanceKey).flatMap(Appearance.init) ?? .auto
    showsTerrain = defaults.bool(forKey: Constants.terrainKey)
    showsSubway = defaults.bool(forKey: Constants.subwayKey)
    showsZoomButtons = defaults.bool(forKey: Constants.zoomButtonsKey)
    buildings3d = defaults.bool(forKey: Constants.buildings3dKey)
    largeFont = defaults.bool(forKey: Constants.largeFontKey)
    namePlacement = WatchNamePlacement(rawValue: defaults.integer(forKey: Constants.namePlacementKey)) ?? .bottom
    transliteration = defaults.bool(forKey: Constants.transliterationKey)
    imperialUnits = Self.isImperial
    autoZoom = defaults.object(forKey: Constants.autoZoomKey) as? Bool ?? true
    usesCompass = defaults.object(forKey: Constants.compassKey) as? Bool ?? true
    gpsMode = WatchGpsMode(rawValue: defaults.integer(forKey: Constants.gpsModeKey)) ?? .auto
    super.init()
    powerState.gpsMode = gpsMode
    MWMWatchMap.setTransliteration(transliteration)
    MWMWatchMap.setImperialUnits(imperialUnits)

    locationManager.delegate = self
    // On foot or on a bike, also when only looking at the map.
    locationManager.activityType = .fitness
    locationManager.requestWhenInUseAuthorization()
    for name in [Notification.Name.NSProcessInfoPowerStateDidChange, ProcessInfo.thermalStateDidChangeNotification] {
      NotificationCenter.default.publisher(for: name)
        .receive(on: DispatchQueue.main)
        .sink { [weak self] _ in self?.updatePower() }
        .store(in: &subscriptions)
    }
    updatePower()
    // watchOS ends apps over their memory limit without a warning: the tiles go first.
    memoryPressure.setEventHandler { [weak self] in
      Task { @MainActor in self?.trimCaches() }
    }
    memoryPressure.activate()

    let scale = scale
    let language = Locale.current.language.languageCode?.identifier ?? "en"
    let core = core
    let directory = WatchLibrary.mapsDirectory.path
    let hiking = showsHikingTrails, cycling = showsCyclingTrails, terrain = showsTerrain, subway = showsSubway
    let buildings3d = buildings3d, largeFont = largeFont, namePlacement = namePlacement
    let terrainDirectory = WatchLibrary.terrainDirectory.path
    queue.async { [weak self] in
      let map = MWMWatchMap(scale: scale, language: language)
      map.registerMaps(inDirectory: directory)
      map.registerTerrain(inDirectory: terrainDirectory)
      map.setTrails(hiking: hiking, cycling: cycling)
      map.setTerrain(visible: terrain)
      map.setSubway(visible: subway)
      map.setBuildings3d(buildings3d)
      map.setLargeFont(largeFont)
      map.setNamePlacement(namePlacement)
      core.map = map
      let hasMaps = map.hasCountryMaps
      let mapsCenter = map.countryMapsCenter
      let countryIds = map.countryMapIds
      let versions = map.mapVersions.mapValues(\.int64Value)
      DispatchQueue.main.async {
        guard let self else { return }
        self.map = map
        self.applyStyle()
        self.hasMaps = hasMaps
        self.onMapsChanged?(WatchMapCore(map: map, countryIds: countryIds, versions: versions))
        if !self.hasSavedCenter, self.myLocation == nil {
          self.center = mapsCenter
        }
        self.requestRender()
      }
    }
  }

  func setScreenSize(_ size: CGSize) {
    let sizePx = CGSize(width: (size.width * scale).rounded(), height: (size.height * scale).rounded())
    guard sizePx != self.sizePx else { return }
    self.sizePx = sizePx
    requestRender()
  }

  func drag(by translation: CGSize) {
    guard let map else { return }
    isDragging = true
    frameOffset = CGSize(width: frameOffset.width + translation.width, height: frameOffset.height + translation.height)
    isFollowing = false
    returnToPositionLater()
    center = map.center(byDragging: center, zoom: zoom, heading: navigationView.heading,
                        deltaPx: CGPoint(x: translation.width * scale, y: translation.height * scale))
    requestRender()
  }

  private var returnToPosition: Task<Void, Never>?

  /// While navigating the map comes back to the position a while after the user moved it, as the phone's
  /// does after 20 s; sooner on a watch, glanced at.
  private func returnToPositionLater() {
    guard isNavigating else { return }
    returnToPosition?.cancel()
    returnToPosition = Task { @MainActor [weak self] in
      try? await Task.sleep(for: .seconds(10))
      guard let self, !Task.isCancelled, isNavigating, !isFollowing else { return }
      showMyPosition()
    }
  }

  func zoomIn() {
    animateZoom(to: min((zoomAnimation == nil ? zoom : zoomTarget).rounded() + 1, MWMWatchMap.maxZoom))
  }

  func zoomOut() {
    animateZoom(to: max((zoomAnimation == nil ? zoom : zoomTarget).rounded() - 1, MWMWatchMap.minZoom))
  }

  private var zoomAnimation: Task<Void, Never>?
  private var zoomTarget = 0.0

  /// Smoothly, as the phone's buttons zoom: frames come as fast as they are drawn, with the tiles of the
  /// zooms around until the new ones are ready.
  private func animateZoom(to target: Double) {
    zoomAnimation?.cancel()
    zoomTarget = target
    let from = zoom
    let duration = 0.3
    let start = Date.now
    zoomAnimation = Task { @MainActor [weak self] in
      while let self, !Task.isCancelled {
        let progress = min(Date.now.timeIntervalSince(start) / duration, 1)
        // Ease out, as the system's animations.
        zoom = from + (target - from) * (1 - pow(1 - progress, 3))
        if progress >= 1 {
          zoomAnimation = nil
          break
        }
        try? await Task.sleep(for: .milliseconds(16))
      }
    }
  }

  func showMyPosition() {
    isFollowing = true
    if let shown = shownCoordinate {
      center = shown
      let minZoom = isNavigating ? Constants.navigationZoom : Constants.myPositionZoom
      if zoom < minZoom {
        zoom = minZoom
      }
      requestRender()
    }
  }

  /// Shows the point at a street zoom.
  func show(_ coordinate: CLLocationCoordinate2D) {
    isFollowing = false
    center = coordinate
    zoom = max(zoom, Constants.myPositionZoom)
    requestRender()
    saveState()
  }

  /// Moves the map by the points smoothly, as a drag would: the last frame follows and new ones come at the
  /// drag's rate. `progress` gets the eased share moved, for what moves with the map.
  func animatePan(by translation: CGSize, duration: Double = 0.35, progress: @escaping (Double) -> Void) async {
    let start = Date.now
    var moved = CGSize.zero
    while !Task.isCancelled {
      let time = min(Date.now.timeIntervalSince(start) / duration, 1)
      // Ease out, as the system's animations and the zoom's.
      let share = 1 - pow(1 - time, 3)
      let step = CGSize(width: translation.width * share - moved.width,
                        height: translation.height * share - moved.height)
      drag(by: step)
      moved = CGSize(width: moved.width + step.width, height: moved.height + step.height)
      progress(share)
      if time >= 1 {
        break
      }
      try? await Task.sleep(for: .milliseconds(16))
    }
    endDrag()
  }

  /// Where the point of the map is on the screen now, in points: marks over the map follow its moves.
  func screenPoint(of coordinate: CLLocationCoordinate2D) -> CGPoint? {
    guard let map, sizePx.width > 0 else { return nil }
    let point = map.point(at: coordinate, center: center, zoom: zoom, sizePx: sizePx)
    return CGPoint(x: point.x / scale, y: point.y / scale)
  }

  /// Brings the point to the screen's middle smoothly, as a drag would.
  func slide(to coordinate: CLLocationCoordinate2D) async {
    guard let point = screenPoint(of: coordinate) else { return }
    let center = screenCenter
    await animatePan(by: CGSize(width: center.x - point.x, height: center.y - point.y)) { _ in }
  }

  /// The middle of the map's view, in points.
  var screenCenter: CGPoint {
    CGPoint(x: sizePx.width / scale / 2, y: sizePx.height / scale / 2)
  }

  /// Shows the whole area of the points.
  func show(_ latLons: [(Double, Double)]) {
    guard let map, !latLons.isEmpty, sizePx.width > 0 else { return }
    let lats = latLons.map(\.0), lons = latLons.map(\.1)
    let southWest = CLLocationCoordinate2D(latitude: lats.min()!, longitude: lons.min()!)
    let northEast = CLLocationCoordinate2D(latitude: lats.max()!, longitude: lons.max()!)
    isFollowing = false
    center = CLLocationCoordinate2D(latitude: (southWest.latitude + northEast.latitude) / 2,
                                    longitude: (southWest.longitude + northEast.longitude) / 2)
    zoom = map.zoomToFit(southWest: southWest, northEast: northEast, sizePx: sizePx)
    requestRender()
    saveState()
  }

  /// The finger is lifted: the frame is drawn for where the map stopped.
  func endDrag() {
    isDragging = false
    requestRender()
    saveState()
  }

  func saveState() {
    let defaults = UserDefaults.standard
    defaults.set(center.latitude, forKey: Constants.latitudeKey)
    defaults.set(center.longitude, forKey: Constants.longitudeKey)
    defaults.set(zoom, forKey: Constants.zoomKey)
  }

  // MARK: - Route, bookmarks and tracks

  /// The approach to the route's start, apart from the route.
  func setApproach(_ polyline: WatchPolyline?) {
    let latLons = polyline?.coordinates
    let core = core
    queue.async { core.map?.setApproachLatLons(latLons) }
    requestRender()
  }

  func setRoute(_ state: WatchRouteState, isNew: Bool) {
    let latLons = state.polyline?.coordinates
    let core = core
    queue.async { core.map?.setRouteLatLons(latLons) }
    let startsNavigation = state.isNavigating && !isNavigating
    isNavigating = state.isNavigating
    updateMapHeading(force: true)
    moveShown()
    if startsNavigation {
      isNorthUpNavigating = false
      showMyPosition()
    } else if isNew, !state.isNavigating, let polyline = state.polyline {
      show(polyline.latLons)
    }
    requestRender()
  }

  func setCollections(_ collections: [WatchLibrary.Collection]) {
    var tracks = [WatchMapTrack]()
    var bookmarks = [WatchMapBookmark]()
    for collection in collections where collection.isVisible {
      for track in collection.bookmarks.tracks {
        tracks += track.parts.map { WatchMapTrack(latLons: $0.coordinates, argb: track.color) }
      }
      // The places saved with the heart are hearts, as the button that saved them.
      let shape: WatchMarkShape = collection.id == WatchLibrary.myPlacesId ? .heart : .dot
      bookmarks += collection.bookmarks.bookmarks.map {
        WatchMapBookmark(coordinate: CLLocationCoordinate2D(latitude: $0.latitude, longitude: $0.longitude),
                         argb: $0.color, name: $0.name, shape: shape)
      }
    }
    collectionTracks = tracks
    collectionBookmarks = bookmarks
    updateTracks()
  }

  /// A trail of the map data shown over the tracks, nil hides it.
  func highlight(trail lines: [WatchPolyline], argb: UInt32) {
    highlightedTrail = lines.map { WatchMapTrack(latLons: $0.coordinates, argb: argb, selected: true) }
    updateTracks()
  }

  /// The stops of the route, numbered in their order as on the phone, and its start when it is not the user.
  /// The regions of the maps on the watch, shown zoomed out.
  func setRegions(_ rings: [Data]) {
    let core = core
    queue.async { core.map?.setRegions(rings) }
    requestRender()
  }

  func setStops(_ coordinates: [CLLocationCoordinate2D], start: CLLocationCoordinate2D?,
                finish: CLLocationCoordinate2D? = nil) {
    // The phone's colors of intermediate and start route points.
    let stopColor: UInt32 = 0xFFFF_9800
    let startColor: UInt32 = 0xFF1E_96F0
    let finishColor: UInt32 = 0xFF4C_AF50
    stopMarks = coordinates.enumerated().map {
      WatchMapBookmark(coordinate: $1, argb: stopColor, name: Navigator.letter(ofStop: $0), routePoint: true)
    } + [start.map { WatchMapBookmark(coordinate: $0, argb: startColor, name: "A", routePoint: true) },
         finish.map { WatchMapBookmark(coordinate: $0, argb: finishColor, name: "B", routePoint: true) }].compactMap { $0 }
    updateTracks()
  }

  /// The place selected on the map, marked with a pin; nil hides it.
  func setSelection(_ coordinate: CLLocationCoordinate2D?) {
    // The phone's selection pin is red.
    let selectionColor: UInt32 = 0xFFE5_3935
    // A halo around the object's icon: the icon stays seen, the selection is seen too.
    selectionMark = coordinate.map { WatchMapBookmark(coordinate: $0, argb: selectionColor, name: "", shape: .halo) }
    updateTracks()
  }

  /// What is under a point of the screen, as the phone's map finds it for a tap.
  struct Tap {
    var coordinate: CLLocationCoordinate2D
    /// A fingertip around the point.
    var radiusMeters: Double
    /// The object of the map within the fingertip.
    var place: WatchPlace?
    /// From the point to the object's icon or label, 0 on it.
    var placeDistanceMeters = 0.0
  }

  func tap(atScreenPoint point: CGPoint) async -> Tap? {
    let center = center, zoom = zoom, sizePx = sizePx, scale = scale, core = core
    // A fingertip around the point: lines are thin on a watch.
    let radiusPx = 22 * scale
    return await withCheckedContinuation { continuation in
      queue.async {
        guard let map = core.map else {
          continuation.resume(returning: nil)
          return
        }
        let pointPx = CGPoint(x: point.x * scale, y: point.y * scale)
        let coordinate = map.coordinate(atPoint: pointPx, center: center, zoom: zoom, sizePx: sizePx)
        let edge = map.coordinate(atPoint: CGPoint(x: pointPx.x + radiusPx, y: pointPx.y), center: center, zoom: zoom,
                                  sizePx: sizePx)
        let radius = CLLocation(latitude: coordinate.latitude, longitude: coordinate.longitude)
          .distance(from: CLLocation(latitude: edge.latitude, longitude: edge.longitude))
        let place = map.place(atPoint: pointPx, radiusPx: radiusPx)
        continuation.resume(returning: Tap(coordinate: coordinate, radiusMeters: radius,
                                           place: place,
                                           placeDistanceMeters: radius * Double(place?.distancePx ?? 0) / radiusPx))
      }
    }
  }

  /// What the place page tells about the object, nil for a mark of the user.
  /// Meters above the sea there, from the terrain files.
  func elevation(at coordinate: CLLocationCoordinate2D) async -> Double? {
    let core = core
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: core.map?.elevation(at: coordinate)?.doubleValue) }
    }
  }

  func info(of place: WatchPlace) async -> WatchPlaceInfo? {
    let core = core
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: core.map?.info(of: place)) }
    }
  }

  /// Whether the trails of the kind are drawn on the map now, so that a tap may select one.
  func showsTrails(of kind: WatchTrailKind) -> Bool {
    // As drape, the trails are drawn from this zoom.
    let trailsMinZoom = 12.0
    return zoom >= trailsMinZoom - 0.5 && isTrailLayerOn(for: kind)
  }

  /// The layer of the trails of the kind is turned on.
  func isTrailLayerOn(for kind: WatchTrailKind) -> Bool {
    switch kind {
    case .foot, .hiking: showsHikingTrails
    case .bicycle, .mountainBike: showsCyclingTrails
    @unknown default: false
    }
  }

  private func updateTracks() {
    let tracks = collectionTracks + highlightedTrail
    let bookmarks = collectionBookmarks + stopMarks + [selectionMark].compactMap { $0 }
    let core = core
    queue.async { core.map?.setTracks(tracks, bookmarks: bookmarks) }
    requestRender()
  }

  private func trailsDidChange() {
    let defaults = UserDefaults.standard
    defaults.set(showsHikingTrails, forKey: Constants.hikingTrailsKey)
    defaults.set(showsCyclingTrails, forKey: Constants.cyclingTrailsKey)
    let hiking = showsHikingTrails, cycling = showsCyclingTrails, core = core
    queue.async { core.map?.setTrails(hiking: hiking, cycling: cycling) }
    requestRender()
  }

  private func styleDidChange() {
    let defaults = UserDefaults.standard
    defaults.set(isOutdoors, forKey: Constants.outdoorsKey)
    defaults.set(appearance.rawValue, forKey: Constants.appearanceKey)
    applyStyle()
  }

  private func applyStyle() {
    guard map != nil else { return }
    let dark = switch appearance {
    case .light: false
    case .dark: true
    case .auto: myLocation.map { MWMWatchMap.isNight(at: $0.coordinate) } ?? false
    }
    let outdoors = isOutdoors
    guard appliedStyle?.outdoors != outdoors || appliedStyle?.dark != dark else { return }
    appliedStyle = (outdoors, dark)
    isDarkMap = dark
    let core = core
    queue.async { core.map?.setStyle(outdoors: outdoors, dark: dark) }
    requestRender()
  }

  // MARK: - Map files

  /// Moves a received map into the maps directory, replacing an older one, and shows it.
  func installMap(from url: URL, id: String, completion: @escaping @MainActor () -> Void) {
    let destination = WatchLibrary.mapURL(id: id)
    let core = core, logger = logger
    queue.async { [weak self] in
      let map = core.map
      map?.deregisterMap(atPath: destination.path)
      do {
        try? FileManager.default.removeItem(at: destination)
        try FileManager.default.moveItem(at: url, to: destination)
      } catch {
        logger.error("Cannot install map \(id): \(error.localizedDescription)")
      }
      if map?.registerMap(atPath: destination.path) == false {
        logger.error("Cannot register map \(id)")
      }
      let hasMaps = map?.hasCountryMaps ?? false
      let countryIds = map?.countryMapIds ?? []
      let versions = map?.mapVersions.mapValues(\.int64Value) ?? [:]
      DispatchQueue.main.async {
        self?.mapsDidChange(hasMaps: hasMaps, countryIds: countryIds, versions: versions)
        completion()
      }
    }
  }

  /// Moves a downloaded terrain file to its place, as on the phone, and shows it.
  func installTerrain(from url: URL, block: WatchTerrainBlock) {
    let destination = WatchLibrary.terrainDirectory.appendingPathComponent(block.localPath)
    let core = core, logger = logger
    queue.async { [weak self] in
      do {
        try FileManager.default.createDirectory(at: destination.deletingLastPathComponent(),
                                                withIntermediateDirectories: true)
        try? FileManager.default.removeItem(at: destination)
        try FileManager.default.moveItem(at: url, to: destination)
      } catch {
        logger.error("Cannot install terrain \(block.blockId): \(error.localizedDescription)")
      }
      core.map?.registerTerrain(inDirectory: WatchLibrary.terrainDirectory.path)
      DispatchQueue.main.async { self?.terrainDidChange() }
    }
  }

  private func terrainDidChange() {
    terrainChanges += 1
    requestRender()
  }

  func deleteTerrain(_ blocks: [WatchTerrainBlock]) {
    let core = core
    queue.async { [weak self] in
      core.map?.deregisterTerrain(blocks.map(\.blockId))
      for block in blocks {
        try? FileManager.default.removeItem(at: WatchLibrary.terrainDirectory.appendingPathComponent(block.localPath))
      }
      DispatchQueue.main.async { self?.terrainDidChange() }
    }
  }

  func deleteMap(_ url: URL, completion: @escaping @MainActor () -> Void) {
    let core = core
    queue.async { [weak self] in
      core.map?.deregisterMap(atPath: url.path)
      try? FileManager.default.removeItem(at: url)
      let hasMaps = core.map?.hasCountryMaps ?? false
      let countryIds = core.map?.countryMapIds ?? []
      let versions = core.map?.mapVersions.mapValues(\.int64Value) ?? [:]
      DispatchQueue.main.async {
        self?.mapsDidChange(hasMaps: hasMaps, countryIds: countryIds, versions: versions)
        completion()
      }
    }
  }

  private func mapsDidChange(hasMaps: Bool, countryIds: [String], versions: [String: Int64]) {
    let hadMaps = self.hasMaps
    self.hasMaps = hasMaps
    if let map {
      onMapsChanged?(WatchMapCore(map: map, countryIds: countryIds, versions: versions))
    }
    if !hadMaps, hasMaps, myLocation == nil, let map {
      center = map.countryMapsCenter
    }
    requestRender()
  }

  // MARK: - Rendering

  /// While navigating and following the position, the map turns with the user, as the phone's and
  /// outdoor apps' navigation do, and the position sits low to show more of the way ahead; north up
  /// otherwise.
  private var navigationView: (heading: Double, centerOffsetPx: CGFloat) {
    guard isFollowing, isNavigating || isHeadingUp else { return (0, 0) }
    // Navigating: below the middle, above the panel of what is left.
    let offsetShare = isNavigating ? 0.15 : 0
    return (isNavigating && isNorthUpNavigating ? 0 : shownMapHeading, sizePx.height * offsetShare)
  }

  /// The heading of the map while navigating or along the compass; changes of a few degrees are not drawn.
  @Published private var mapHeading = 0.0
  /// The arrow on the route's line while navigating, from the last position the guidance matched.
  private var routeSnap: Navigator.RouteSnap?

  func setRouteSnap(_ snap: Navigator.RouteSnap?) {
    routeSnap = snap
    updateMapHeading()
    moveShown()
    requestRender()
  }

  /// Where the arrow is: the position, moved onto the route as the guidance last did until it matches the
  /// next one, not to jump between them.
  private var shownCoordinate: CLLocationCoordinate2D? {
    guard let location = myLocation else { return nil }
    guard let snap = routeSnap else { return location.coordinate }
    return CLLocationCoordinate2D(latitude: location.coordinate.latitude + snap.latitudeOffset,
                                  longitude: location.coordinate.longitude + snap.longitudeOffset)
  }

  // MARK: Smooth movement

  /// What is drawn: the position, the map's heading and the arrow's bearing on their way to the latest ones.
  private var shownPosition: CLLocationCoordinate2D?
  @Published private var shownMapHeading = 0.0
  private var shownBearing = -1.0
  private var smoothing: Task<Void, Never>?

  /// Only a bright screen glides; Always On and the background draw the latest at once.
  private var smoothsMovement: Bool {
    powerState.isVisible && !powerState.isAlwaysOn
  }

  /// The drawn position, heading and arrow go to the latest ones: at once, or gliding on a bright screen.
  private func moveShown() {
    let target = shownCoordinate
    let jumps = target.flatMap { target in
      shownPosition.map { CLLocation(latitude: $0.latitude, longitude: $0.longitude)
        .distance(from: CLLocation(latitude: target.latitude, longitude: target.longitude))
      }
    }.map { $0 > Constants.smoothingMaxJumpMeters } ?? true
    guard smoothsMovement, !jumps else {
      smoothing?.cancel()
      smoothing = nil
      shownPosition = target
      shownMapHeading = mapHeading
      shownBearing = bearing
      if isFollowing, let target {
        center = target
      }
      return
    }
    guard smoothing == nil else { return }
    smoothing = Task { @MainActor [weak self] in
      var last = ProcessInfo.processInfo.systemUptime
      while !Task.isCancelled {
        try? await Task.sleep(for: .seconds(Constants.smoothingStep))
        guard let self else { return }
        let now = ProcessInfo.processInfo.systemUptime
        let done = stepShown(seconds: now - last)
        last = now
        if isFollowing, let shownPosition {
          center = shownPosition
        }
        requestRender()
        if done {
          break
        }
      }
      self?.smoothing = nil
    }
  }

  /// One step of the glide; true once the drawn values are at the latest ones.
  private func stepShown(seconds: TimeInterval) -> Bool {
    let position = 1 - exp(-seconds / Constants.positionSmoothingSeconds)
    let turn = 1 - exp(-seconds / Constants.turnSmoothingSeconds)
    var done = true
    if let target = shownCoordinate, let current = shownPosition {
      let next = CLLocationCoordinate2D(latitude: current.latitude + (target.latitude - current.latitude) * position,
                                        longitude: current.longitude + (target.longitude - current.longitude) * position)
      let left = CLLocation(latitude: next.latitude, longitude: next.longitude)
        .distance(from: CLLocation(latitude: target.latitude, longitude: target.longitude))
      shownPosition = left < 0.3 ? target : next
      done = done && left < 0.3
    } else {
      shownPosition = shownCoordinate
    }
    let (heading, headingDone) = Self.turn(shownMapHeading, toward: mapHeading, share: turn)
    shownMapHeading = heading
    if bearing < 0 || shownBearing < 0 {
      shownBearing = bearing
    } else {
      let (arrow, arrowDone) = Self.turn(shownBearing, toward: bearing, share: turn)
      shownBearing = arrow
      done = done && arrowDone
    }
    return done && headingDone
  }

  /// An angle turned by a share of the shortest way toward another; whether it is there.
  private static func turn(_ angle: Double, toward target: Double, share: Double) -> (Double, Bool) {
    let difference = (target - angle + 540).truncatingRemainder(dividingBy: 360) - 180
    guard abs(difference) > 0.5 else { return (target, true) }
    return ((angle + difference * share + 360).truncatingRemainder(dividingBy: 360), false)
  }

  private func updateMapHeading(force: Bool = false) {
    // Only a turned map follows: a north up one is not redrawn by the wrist's turns.
    guard isNavigating || isHeadingUp else { return }
    let minChange = 5.0
    // Along the compass, as asked; navigating, the way the user goes.
    let target = isHeadingUp && !isNavigating ? (heading ?? bearing) : bearing
    guard target >= 0 else { return }
    let diff = abs((target - mapHeading + 540).truncatingRemainder(dividingBy: 360) - 180)
    if force || diff >= minChange {
      mapHeading = target
    }
  }

  /// Where the arrow of the position points, as on the phone: the course when moving, the compass
  /// otherwise; negative when neither is known.
  private var bearing: Double {
    guard let moving = movingCourse else { return heading ?? -1 }
    // On the route, along it, as the phone's arrow: the course's noise does not turn it. Not when going
    // across or against it (our choice: within a quarter turn).
    if let snap = routeSnap, snap.course >= 0 {
      let difference = abs((moving - snap.course + 540).truncatingRemainder(dividingBy: 360) - 180)
      if difference < 90 {
        return snap.course
      }
    }
    return moving
  }

  /// The course while moving: the watch's, or from the last positions.
  private var movingCourse: Double? {
    if let location = myLocation, location.course >= 0, location.speed >= Constants.minCourseSpeed {
      return location.course
    }
    if let derived = derivedMotion, let location = myLocation,
       location.timestamp.timeIntervalSince(derived.time) < Constants.derivedMotionLifetime {
      return derived.course
    }
    return nil
  }

  /// The speed for the auto zoom: the watch's, or from the last positions when it gives none.
  private var speed: Double {
    if let location = myLocation, location.speed >= 0 {
      return location.speed
    }
    if let derived = derivedMotion, let location = myLocation,
       location.timestamp.timeIntervalSince(derived.time) < Constants.derivedMotionLifetime {
      return derived.speed
    }
    return -1
  }

  /// The course and speed from the last positions when the watch gives none, as positions from the phone
  /// or of ten meters often come: the arrow points the way walked rather than becoming a dot.
  private func updateDerivedMotion(_ location: CLLocation) {
    guard location.course < 0 || location.speed < 0 else {
      derivedMotion = nil
      motionAnchor = location
      return
    }
    guard let anchor = motionAnchor else {
      motionAnchor = location
      return
    }
    let meters = location.distance(from: anchor)
    let seconds = location.timestamp.timeIntervalSince(anchor.timestamp)
    // Beyond the positions' noise (our choice: their accuracy, at least ten meters).
    guard meters >= max(10, location.horizontalAccuracy), seconds > 0 else {
      if seconds > Constants.derivedMotionLifetime {
        motionAnchor = location
      }
      return
    }
    let speed = meters / seconds
    derivedMotion = speed >= Constants.minCourseSpeed
      ? (course: Self.course(from: anchor.coordinate, to: location.coordinate), speed: speed, time: location.timestamp)
      : nil
    motionAnchor = location
  }

  /// The initial great-circle bearing in degrees clockwise from the north.
  private static func course(from: CLLocationCoordinate2D, to: CLLocationCoordinate2D) -> Double {
    let lat1 = from.latitude * .pi / 180, lat2 = to.latitude * .pi / 180
    let dLon = (to.longitude - from.longitude) * .pi / 180
    let y = sin(dLon) * cos(lat2)
    let x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dLon)
    return (atan2(y, x) * 180 / .pi + 360).truncatingRemainder(dividingBy: 360)
  }

  private func requestRender() {
    guard map != nil, sizePx.width > 0, powerPlan.drawsMap else { return }
    if isRendering {
      needsRender = true
      return
    }
    let now = ProcessInfo.processInfo.systemUptime
    // While dragging or zooming the last frame follows the finger (frameOffset) or the crown (frameScale):
    // fewer frames are composed.
    let isMoving = isDragging || smoothing != nil || now - lastZoomChange < Constants.dragFrameInterval * 2
    let interval = max(powerPlan.minFrameIntervalSeconds, isMoving ? Constants.dragFrameInterval : 0)
    let wait = lastFrameTime + interval - now
    if wait > 0 {
      // The changes until then go into one frame.
      if delayedRender == nil {
        delayedRender = Task { @MainActor [weak self] in
          try? await Task.sleep(for: .seconds(wait))
          self?.delayedRender = nil
          self?.requestRender()
        }
      }
      return
    }
    lastFrameTime = now
    isRendering = true
    let center = center, zoom = zoom, sizePx = sizePx, location = myLocation, core = core, bearing = shownBearing
    let shown = shownPosition ?? shownCoordinate
    let view = navigationView
    let offset = frameOffset
    queue.async { [weak self] in
      guard let map = core.map else { return }
      map.setHeading(view.heading, centerOffsetPx: view.centerOffsetPx)
      if let location {
        map.setMyPosition(shown ?? location.coordinate, accuracy: location.horizontalAccuracy, bearing: bearing,
                          visible: true)
      } else {
        map.setMyPosition(CLLocationCoordinate2D(), accuracy: 0, bearing: -1, visible: false)
      }
      var pendingTiles = 0
      let frame = map.newFrame(withCenter: center, zoom: zoom, sizePx: sizePx, pendingTiles: &pendingTiles)
      let hasMovedLabels = map.hasMovedLabels
      DispatchQueue.main.async {
        guard let self else { return }
        if let frame {
          self.frame = frame
          // The frame is drawn where the finger was at the request; it follows the rest of the drag.
          self.frameOffset = CGSize(width: self.frameOffset.width - offset.width,
                                    height: self.frameOffset.height - offset.height)
          self.frameZoom = zoom
          self.frameAnchor = UnitPoint(x: 0.5, y: 0.5 + view.centerOffsetPx / max(sizePx.height, 1))
        }
        self.isRendering = false
        if self.needsRender {
          self.needsRender = false
          self.requestRender()
        } else if pendingTiles > 0 {
          self.renderPendingTiles()
        } else if hasMovedLabels {
          self.placeLabelsLater()
        }
      }
    }
  }

  /// When the map stops, its labels are placed for it.
  private func placeLabelsLater() {
    labelsRender?.cancel()
    labelsRender = Task { @MainActor [weak self] in
      try? await Task.sleep(for: .seconds(Constants.labelsDelay))
      guard let self, !Task.isCancelled else { return }
      requestRender()
    }
  }

  private func renderPendingTiles() {
    isRendering = true
    let core = core
    queue.async { [weak self] in
      // A frame after each batch of tiles, not after each tile: a frame costs as much as a simple tile.
      _ = core.map?.renderPendingTiles(for: Constants.tilesBatchSeconds)
      DispatchQueue.main.async {
        guard let self else { return }
        self.isRendering = false
        self.needsRender = false
        self.requestRender()
      }
    }
  }

  private func didUpdate(_ location: CLLocation) {
    if isMotionRunning {
      power.position(latitude: location.coordinate.latitude, longitude: location.coordinate.longitude,
                     accuracy: location.horizontalAccuracy, time: ProcessInfo.processInfo.systemUptime)
      if powerState.isStationary {
        // Coarse positions on a rest only tell when the user leaves: they would move the arrow and the
        // guidance off the way.
        checkRest()
        return
      }
    }
    let isFirst = myLocation == nil
    updateDerivedMotion(location)
    myLocation = location
    updateMapHeading()
    onLocation?(location)
    if appearance == .auto, Date.now.timeIntervalSince(lastAppearanceCheck) > Constants.appearanceCheckInterval {
      lastAppearanceCheck = .now
      applyStyle()
    }
    if isFollowing || (isFirst && !hasSavedCenter) {
      isFollowing = true
      if isNavigating, autoZoom, speed >= 0 {
        let target = Constants.autoZoomMax - log2(max(speed, Constants.autoZoomBaseSpeed) /
          Constants.autoZoomBaseSpeed)
        let clamped = min(max(target, Constants.autoZoomMin), Constants.autoZoomMax)
        // Steps of a quarter level, not to redraw the tiles at every speed change.
        if abs(clamped - zoom) >= 0.25 {
          zoom = (clamped * 4).rounded() / 4
        }
      }
    }
    moveShown()
    requestRender()
  }
}

// MARK: - Power

/// The sensors and the frames follow what the user sees and does (WatchPower): no positions with the wrist
/// down unless guiding or recording, no compass off the map, a dimmed frame once a second in Always On, the
/// precise positions paused on a rest.
extension MapModel {
  /// The screen is bright, dimmed with the wrist down (Always On), or the app is in the background.
  func setScreen(isVisible: Bool, isAlwaysOn: Bool) {
    guard powerState.isVisible != isVisible || powerState.isAlwaysOn != isAlwaysOn else { return }
    powerState.isVisible = isVisible
    powerState.isAlwaysOn = isAlwaysOn
    // Gliding only on a bright screen: dimmed, the latest at once.
    moveShown()
    updatePower()
    if !isVisible, !isAlwaysOn {
      // A suspended app holding less memory is ended later: the glance back starts warm.
      trimCaches()
    }
  }

  private func trimCaches() {
    let core = core
    queue.async { core.map?.trimCaches() }
  }

  /// The map is on screen, not a list or a card over it.
  func setMapShown(_ isShown: Bool) {
    guard powerState.isMapShown != isShown else { return }
    powerState.isMapShown = isShown
    updatePower()
  }

  /// A navigation or a track recording runs: it needs every position, also with the screen off.
  func setActive(_ isActive: Bool) {
    guard powerState.isActive != isActive else { return }
    powerState.isActive = isActive
    updatePower()
  }

  private func updatePower() {
    powerState.isLowPower = ProcessInfo.processInfo.isLowPowerModeEnabled
    powerState.thermal = WatchThermal(rawValue: ProcessInfo.processInfo.thermalState.rawValue) ?? .nominal
    updateMotion()
    powerState.isStationary = isMotionRunning && power.isStationary
    let old = powerPlan
    let plan = WatchPower.plan(for: powerState)
    powerPlan = plan

    locationManager.allowsBackgroundLocationUpdates = plan.backgroundLocation
    if plan.location == .off {
      if isLocationRunning {
        locationManager.stopUpdatingLocation()
        isLocationRunning = false
      }
    } else {
      locationManager.desiredAccuracy = switch plan.location {
      case .coarse: kCLLocationAccuracyHundredMeters
      case .browse: kCLLocationAccuracyNearestTenMeters
      default: kCLLocationAccuracyBest
      }
      locationManager.distanceFilter = plan.distanceFilterMeters > 0 ? plan.distanceFilterMeters : kCLDistanceFilterNone
      if !isLocationRunning {
        locationManager.startUpdatingLocation()
        isLocationRunning = true
      }
    }

    if plan.compass, usesCompass, CLLocationManager.headingAvailable() {
      locationManager.headingFilter = plan.headingFilterDegrees
      if !isHeadingRunning {
        locationManager.startUpdatingHeading()
        isHeadingRunning = true
      }
    } else if isHeadingRunning {
      locationManager.stopUpdatingHeading()
      isHeadingRunning = false
      // An old direction would point wrong: the arrow follows the course, or becomes a dot.
      heading = nil
    }

    let dimmed = !plan.drawsLabels
    if dimmed != (!old.drawsLabels) || plan.drawsMap != old.drawsMap {
      let core = core
      queue.async { core.map?.setDimmed(dimmed) }
    }
    if plan.drawsMap, !old.drawsMap || plan.drawsLabels != old.drawsLabels || plan.compass != old.compass {
      requestRender()
    }
  }

  /// The motion coprocessor tells a rest cheaply; only while guiding or recording.
  private func updateMotion() {
    // With the maximum accuracy the positions do not pause on a rest: no need to tell it.
    let wants = powerState.isActive && powerState.gpsMode != .maximum && CMMotionActivityManager.isActivityAvailable()
      && ![.denied, .restricted].contains(CMMotionActivityManager.authorizationStatus())
    if wants, !isMotionRunning {
      isMotionRunning = true
      motion.startActivityUpdates(to: .main) { [weak self] activity in
        guard let self, let activity, activity.confidence != .low else { return }
        let isMoving = activity.walking || activity.running || activity.cycling || activity.automotive
        power.motion(isStill: activity.stationary && !isMoving, time: ProcessInfo.processInfo.systemUptime)
        checkRest()
      }
      // Positions stop coming to a user standing still: the time goes on without them.
      restCheck = Task { @MainActor [weak self] in
        while !Task.isCancelled {
          try? await Task.sleep(for: .seconds(15))
          guard let self else { return }
          power.tick(ProcessInfo.processInfo.systemUptime)
          checkRest()
        }
      }
    } else if !wants, isMotionRunning {
      isMotionRunning = false
      motion.stopActivityUpdates()
      restCheck?.cancel()
      restCheck = nil
      power.reset()
    }
  }

  private func checkRest() {
    if power.isStationary != powerState.isStationary {
      logger.info("Rest: \(self.power.isStationary)")
      updatePower()
    }
  }
}

extension MapModel: CLLocationManagerDelegate {
  nonisolated func locationManager(_: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
    guard let location = locations.last, location.horizontalAccuracy >= 0 else { return }
    Task { @MainActor in self.didUpdate(location) }
  }

  nonisolated func locationManager(_: CLLocationManager, didUpdateHeading newHeading: CLHeading) {
    guard newHeading.headingAccuracy >= 0 else { return }
    let heading = newHeading.trueHeading >= 0 ? newHeading.trueHeading : newHeading.magneticHeading
    Task { @MainActor in
      guard self.isHeadingRunning else { return }
      self.heading = heading
      self.updateMapHeading()
      self.moveShown()
      self.requestRender()
    }
  }

  nonisolated func locationManager(_: CLLocationManager, didFailWithError error: Error) {
    Logger(subsystem: "app.organicmaps.watch", category: "location")
      .warning("Location error: \(error.localizedDescription)")
  }
}
