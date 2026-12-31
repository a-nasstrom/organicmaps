import Combine
import CoreLocation
import CoreMotion
import os
import simd
import SwiftUI
import WatchKit

/// The loaded map with its country maps, for routing.
struct WatchMapCore {
  let map: MWMWatchMap
  let countryIds: [String]
  /// Data versions of the registered maps, by file name.
  let versions: [String: Int64]
  /// Maps whose files could not be read, by file name.
  let brokenIds: Set<String>
}

/// How the map is shown: the center, the zoom, the direction at the top in degrees clockwise from the north, the
/// pixels right of and below the middle where the center is and the degrees the map is leaned back by there.
struct MapCamera {
  var center: CLLocationCoordinate2D
  var zoom: Double
  var heading: Double
  var centerOffsetPx: CGPoint
  var tilt = 0.0
}

/// The last frame of the map and what moves over it at the screen's rate. The frame is composed on the CPU, now
/// and then and bigger than the screen; in between the screen's compositor moves, turns and scales it to the
/// camera, as tiled web maps move their tiles. Observed apart from the model: a glide redraws only this layer.
@MainActor
final class MapLayer: ObservableObject {
  struct Frame {
    let image: CGImage
    /// Drawn over the image, each at its place there (MapLabelsView).
    let labels: WatchMapLabels
    /// How the frame shows the map: flat, its center where the tilt asks.
    let camera: MapCamera
    let sizePx: CGSize
    /// What it was composed for.
    let screenPx: CGSize
    let centerOffsetPx: CGPoint
    let tilt: Double
    /// The ground's color, where the image does not reach.
    let background: Color
  }

  /// How the frame, centered on the screen, is drawn now: scaled and turned around its center's point, then
  /// moved by points.
  struct Placement: Equatable {
    var offset = CGSize.zero
    var rotation = 0.0
    var scale = 1.0
    var anchor = UnitPoint.center
    /// All of that and the tilt instead, for columns of the frame's pixels to the screen's; nil on the flat map.
    var projection: simd_double3x3?
  }

  /// The user's position over the map, in points of the screen.
  struct Position: Equatable {
    var point: CGPoint
    /// The dot, then the arrow over it (libs/wearable/position_mark.hpp); 0 for neither.
    var dotRadius: CGFloat
    var arrowSize: CGFloat
    /// From the point to the arrow's middle, along its angle.
    var arrowOffset: CGFloat
    /// Of both, outside the fill.
    var edge: CGFloat
    /// Where the arrow points, degrees clockwise from the screen's up.
    var angle: Double
    var accuracyRadius: CGFloat
    /// The position lost: the mark dimmed, as the last one known.
    var isDimmed = false
  }

  @Published fileprivate(set) var frame: Frame?
  @Published fileprivate(set) var placement = Placement()
  @Published fileprivate(set) var position: Position?
  /// Where the name of the way being followed is, points of the screen; nil while it has no place.
  @Published fileprivate(set) var wayNameFrame: CGRect?
}

/// The position as drawn, apart from the model: only the distances are read again with each one.
final class UserPosition: ObservableObject {
  @Published fileprivate(set) var coordinate: CLLocationCoordinate2D?
}

/// Where the north is on the screen, degrees clockwise from its top, apart from the model: only an arrow of the guidance
/// is drawn again with each degree.
final class NorthOnScreen: ObservableObject {
  @Published private(set) var degrees = 0.0

  /// Less than a degree is not seen.
  fileprivate func update(_ north: Double) {
    if abs((north - degrees + 540).truncatingRemainder(dividingBy: 360) - 180) >= 1 {
      degrees = north
    }
  }
}

/// Map state of the watch app. Frames are drawn on a serial queue; at most one job runs at a time and
/// tiles missing in a frame are rendered one by one, each followed by a new frame.
@MainActor
final class MapModel: NSObject, ObservableObject {
  /// The followed position goes to its new place on the screen for this long, and what makes way for it.
  nonisolated static let glideSeconds = 0.35

  private enum Constants {
    static let defaultZoom = 15.0
    static let myPositionZoom = 16.0
    static let latitudeKey = "WatchMapLatitude"
    static let longitudeKey = "WatchMapLongitude"
    static let zoomKey = "WatchMapZoom"
    /// The user's last position.
    static let placeKey = "WatchLastPlace"
    static let hikingTrailsKey = "WatchTrailsHiking"
    static let cyclingTrailsKey = "WatchTrailsCycling"
    static let outdoorsKey = "WatchMapOutdoors"
    static let terrainKey = "WatchMapTerrain"
    static let largeFontKey = "WatchLargeFont"
    static let namePlacementKey = "WatchNamePlacement"
    /// The position's mark around its point, with its rim, points: no place's name is under it.
    static let positionReach: CGFloat = 12
    static let autoZoomKey = "WatchAutoZoom"
    static let zoomButtonsKey = "WatchZoomButtons"
    static let noPlacePx = CGPoint(x: -1e6, y: -1e6)
    static let compassKey = "WatchCompass"
    static let gpsModeKey = "WatchGpsMode"
    /// On a bright screen the position, the map's turn and the arrow glide to their new values rather than jump:
    /// the share left falls as e^(-t/τ) (our choice: the position within a second, a turn within some 0.4 s). The
    /// directions themselves are smoothed by the core (WatchHeading); this only animates between its values.
    /// Farther jumps than this are a position fixed anew.
    static let positionSmoothingSeconds = 0.3
    static let turnSmoothingSeconds = 0.12
    static let smoothingMaxJumpMeters = 300.0
    /// Steps of the glides: the last frame moves at the screen's rate, it is not composed anew.
    static let animationStep: TimeInterval = 1.0 / 60
    /// Frames are composed this many points bigger on each side, so that the last one, moved, still fills the
    /// screen; a new one is composed when less than half of it is left (our choice).
    static let frameMarginPoints = 48.0
    /// Back to the position as the phone's camera moves (drape's animation_constants): 7 screens a second,
    /// farther than 1.5 s at once; at least 0.35 s, as the panning here.
    static let returnScreensPerSecond = 7.0
    static let returnMinSeconds = MapModel.glideSeconds
    static let returnMaxSeconds = 1.5
    static let slideSeconds = 0.35
    /// The card of a selected place is laid out within this: the map slides once it is known what the card covers, at
    /// once then, not to the middle and back.
    static let cardLayoutSeconds = 0.1
    /// The map under the mark of a chosen point stands once nothing moved it for this long (our choice).
    static let pickSettleSeconds = 0.2
    static let appearanceKey = "WatchMapAppearance"
    static let tiltKey = "WatchMapTilt"
    /// Frames composed while dragging, as the shifted last frame follows the finger in between.
    static let dragFrameInterval: TimeInterval = 1.0 / 15
    /// After the labels last moved with the map, as MWMWatchMap places them again.
    static let labelsDelay: TimeInterval = 0.2
    static let tilesBatchSeconds: TimeInterval = 0.1
  }

  /// The view chosen, as the phone's appearance setting; automatic is light or dark by the sun at the user's place.
  enum Appearance: String, CaseIterable {
    case auto
    case light
    case dark
    case neonBlue
    case roadster

    fileprivate var core: WatchAppearance {
      switch self {
      case .auto: .auto
      case .light: .light
      case .dark: .dark
      case .neonBlue: .neonBlue
      case .roadster: .roadster
      }
    }
  }

  /// The core map, used only on the render queue.
  private final class Core: @unchecked Sendable {
    var map: MWMWatchMap?
  }

  let layer = MapLayer()
  let scaleRing = ScaleRing()
  let direction = PointDirection()

  @Published private(set) var hasMaps = true
  @Published private(set) var isFollowing = false {
    didSet {
      if !isFollowing {
        isHeadingUp = false
        returning = nil
        leftView = (0, .zero)
      }
    }
  }

  /// Outside navigation the map turns with the user, by the position button's second tap: along the compass, on a
  /// recording along the way; the navigation turns it by itself. Moving the map ends it.
  @Published private(set) var isHeadingUp = false

  /// The compass turns the mark at the position and, when asked, the map. Off, the compass and the frames of the
  /// wrist's turns are spared; on an outing the map still turns along the way.
  @Published var usesCompass: Bool {
    didSet {
      UserDefaults.standard.set(usesCompass, forKey: Constants.compassKey)
      dropHeadingUp()
      updatePower()
      if !usesCompass, oldValue {
        // Where the compass turned the map it does not stay: along the way, or north up until the first course.
        mapHeading = 0
        isMapTurned = false
        updateMapHeading(force: true)
        moveShown()
      }
      requestRender()
    }
  }

  /// No more asked to turn where nothing turns the map: the compass off, without an outing.
  private func dropHeadingUp() {
    if !WatchHeading.mayTurnMap(isOuting: isOuting, usesCompass: usesCompass) {
      isHeadingUp = false
    }
  }

  /// The position button: back to the position, then the map with the user and back north up.
  /// Navigating, the map turns north up and back along the way.
  func tapPositionButton() {
    guard isFollowing, WatchHeading.mayTurnMap(isOuting: isOuting, usesCompass: usesCompass) else {
      showMyPosition()
      return
    }
    if isNavigating {
      isNorthUpNavigating.toggle()
    } else {
      isHeadingUp.toggle()
    }
    updateMapHeading(force: true)
    if !fliesCamera {
      shownMapHeading = mapHeading
    }
    moveShown()
  }

  /// Navigating with the map north up, as asked by the compass; until the next navigation.
  @Published private(set) var isNorthUpNavigating = false
  /// The map turns along the compass or the way while it follows the position.
  @Published private(set) var isMapTurned = false

  /// The compass on the position button while the map turns: where the north is from the watch by the compass,
  /// whichever way the map is turned; without one, the map's north.
  @Published private(set) var compassFace: CompassFace?
  /// The same north by degrees, for the arrows of the guidance.
  let north = NorthOnScreen()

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

  /// The zoom button over the map, which opens the + and the -: off, the double tap and the crown zoom.
  @Published var showsZoomButtons: Bool {
    didSet {
      UserDefaults.standard.set(showsZoomButtons, forKey: Constants.zoomButtonsKey)
      updateFreeArea()
    }
  }

  /// Where the zoom button, its + and its - are, in points: among the other controls (wearable::screen::GetZoomDial);
  /// nil while off or with no room for them.
  @Published private(set) var zoomDial: SpeedDialPlaces?

  /// The + and the - are open: they stay so while the map is zoomed.
  @Published var isZoomDialOpen = false {
    didSet {
      if isZoomDialOpen != oldValue {
        updateFreeArea()
      }
    }
  }

  /// Where the position is while the map follows it beside a panel, in pixels: the zoom button keeps off it and stays
  /// where it was while the map is moved. Off the screen without a panel.
  private var ownPlacePx = Constants.noPlacePx {
    didSet {
      if ownPlacePx != oldValue {
        updateFreeArea()
      }
    }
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
        // Zoomed by the user (the crown, the buttons) or by the following: what was shown stays as it is now.
        if !isFitting {
          fitted = nil
          focus = nil
        }
        lastZoomChange = ProcessInfo.processInfo.systemUptime
        cameraMoves.send()
        cameraDidMove()
        pickMoved()
        saveState()
      }
    }
  }

  let scale = WKInterfaceDevice.current().screenScale

  private(set) var center: CLLocationCoordinate2D {
    didSet {
      // Following, it is set over the same place too, at each step of the arrow's turn.
      if center.latitude != oldValue.latitude || center.longitude != oldValue.longitude {
        cameraMoves.send()
      }
      pickMoved()
    }
  }

  /// The center or the zoom changed.
  let cameraMoves = PassthroughSubject<Void, Never>()

  /// A point of the map is being chosen: the map moves under the mark in its middle.
  @Published private(set) var isPicking = false
  /// What is under the mark.
  let pick = PointPick()
  /// The map followed the position before: it comes back there when nothing is chosen.
  private var returnsAfterPicking = false
  private var pickedAt: TimeInterval = 0
  private var pickTask: Task<Void, Never>?
  private var pickSettling: Task<Void, Never>?
  private var hasSavedCenter: Bool
  private var sizePx: CGSize = .zero
  private(set) var myLocation: CLLocation? {
    didSet {
      user.coordinate = shownCoordinate
      updateLocating()
    }
  }

  /// The first position is looked for: none yet, though they may come.
  @Published private(set) var isLocating = false

  /// For the distances from the user.
  let user = UserPosition()
  private var collectionTracks = [WatchMapTrack]()
  private var collectionBookmarks = [WatchMapBookmark]()
  private var highlightedTrail = [WatchMapTrack]()
  private var selectionMark: WatchMapBookmark?
  private var stopMarks = [WatchMapBookmark]()
  /// Of a route by points.
  private var draftMarks = [WatchMapBookmark]()
  /// The newest position, and those that came together with it, for the recording.
  var onLocation: ((CLLocation, _ earlier: [CLLocation]) -> Void)?
  var onMapsChanged: ((WatchMapCore) -> Void)?
  /// The first whole map is on screen.
  var onDrawn: (() -> Void)?
  private var isNavigating = false
  /// A navigation or a recording goes on: the map is shown close (wearable::screen::GetGuidedZoom).
  private var isOuting: Bool { isNavigating || powerState.isActive }
  /// The outing's zoom is a bicycle's, a level farther than a walk's; so is the phone's route by anything but feet.
  private var zoomsAsBicycle = false
  /// A recovered workout's last journaled position, shown until the first fix.
  private var resumedAt: CLLocationCoordinate2D?
  /// The compass's look and the course of the way, smoothed by the core as on Wear OS.
  private let positionHeading = WatchHeading()
  /// Where the watch looks in degrees clockwise from the north, when the watch has a compass.
  private var heading: CLLocationDirection? {
    let look = positionHeading.look
    return look >= 0 ? look : nil
  }

  /// Moving by the workout's own stop (wearable::PositionTracker): the course is used for the arrow of the way and the
  /// map.
  private var isMoving = false {
    didSet {
      // The session's moving decides whether the course is trusted (review 8 P0-1).
      positionHeading.setMoving(isMoving)
      if isMoving != oldValue {
        updateMapHeading()
      }
    }
  }

  /// No position for a while while the user probably moves: the dot dimmed, no arrow.
  private var isPositionLost = false
  /// Moving and lost for the mark, by the same stop and lost GPS as the workout's: before a workout runs; while it
  /// does, its session's (review 2 R3-9).
  private let positionTracker = WatchPosition(bicycle: false)
  private var workoutMark: WorkoutMark?
  /// The next change of moving or lost without a position.
  private var trackerCheck: Task<Void, Never>?
  /// The style the core map has: outdoors and the view.
  private var appliedStyle: (outdoors: Bool, view: WatchView)?
  /// By the appearance setting or the sun: the whole interface follows.
  @Published private(set) var view = WatchView.light
  /// The controls over the map are more or less see-through by it.
  var isDarkMap: Bool { view != .light }
  /// The user's last position of the time before, where the sun is asked of until the first one comes.
  private let lastPlace: CLLocationCoordinate2D?
  /// Where it was asked of last.
  private var viewPlace: CLLocationCoordinate2D?
  /// When the sun next rises or sets.
  private var viewCheck: Task<Void, Never>?

  private let queue = DispatchQueue(label: "app.organicmaps.watch.render", qos: .userInitiated)
  private let core = Core()
  /// Set on the main thread once the core is loaded, for its pure methods.
  private var map: MWMWatchMap?
  private var isRendering = false
  private var needsRender = false
  private let locationManager = CLLocationManager()
  /// For the circle of the accuracy alone: what is recorded and the guidance go by the other's filter.
  private let accuracyFollower = AccuracyFollower()
  fileprivate let power = WatchPower()
  fileprivate let motion = CMMotionActivityManager()
  fileprivate var powerState = WatchPowerState(isVisible: true, isAlwaysOn: false, isMapShown: true, isMapCovered: false,
                                               isActive: false, isStationary: false, isLowPower: false,
                                               thermal: .nominal, gpsMode: .auto)
  /// The dialogs over the whole of the screen now (CoversMap).
  fileprivate var covers: Set<UUID> = []
  fileprivate var powerPlan = WatchPowerPlan()
  /// The GPS's distance filter of the power plan now, 0 for none.
  var distanceFilterMeters: Double { powerPlan.distanceFilterMeters }

  /// A navigation waits for a recent position to start (review 9 P1-5): the next one at once, standing too, without
  /// the filter of a map looked at.
  var isPositionAwaited = false {
    didSet {
      if isPositionAwaited != oldValue {
        updatePower()
      }
    }
  }

  /// On a rest only coarse positions are asked for, and none is passed on: no position is no lost GPS.
  var isGpsResting: Bool { powerPlan.location == .coarse }
  /// The power plan changed.
  var onPowerPlan: (() -> Void)?
  /// The motion coprocessor tells still or moving, nil once its updates stop (wearable::WorkoutSession::OnMotion).
  var onMotion: ((Bool?) -> Void)?
  fileprivate var isLocationRunning = false
  fileprivate var isHeadingRunning = false
  /// The compass stopped behind a dialog: its last look stays until the next one (WatchPowerPlan.mapRests).
  fileprivate var isLookKept = false
  fileprivate var isMotionRunning = false
  /// The app's notes before the system asks for the position and the motion (AccessNote).
  @Published fileprivate(set) var isAskingLocation = false
  /// Location access refused or restricted: a navigation or a recording is told why it shows no position.
  @Published fileprivate(set) var isLocationDenied = false
  /// Denied to every app: the switch of the whole watch is off.
  @Published fileprivate(set) var isLocationSwitchedOff = false
  /// Positions are to come, sooner or later.
  @Published fileprivate(set) var mayLocate = false
  /// What waits for the location access (`canLocate`).
  fileprivate var afterLocation: (() -> Void)?
  @Published var isTellingLocationOff = false
  @Published fileprivate(set) var isAskingMotion = false
  fileprivate var hasAnsweredMotion = false
  fileprivate var isMotionDeclined = false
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
    lastPlace = (defaults.array(forKey: Constants.placeKey) as? [Double]).flatMap {
      $0.count == 2 ? CLLocationCoordinate2D(latitude: $0[0], longitude: $0[1]) : nil
    }
    zoom = defaults.object(forKey: Constants.zoomKey) == nil ? Constants.defaultZoom
      : defaults.double(forKey: Constants.zoomKey)
    showsHikingTrails = defaults.bool(forKey: Constants.hikingTrailsKey)
    showsCyclingTrails = defaults.bool(forKey: Constants.cyclingTrailsKey)
    // On unless the user turned them off: `bool(forKey:)` tells no and never chosen alike.
    isOutdoors = defaults.object(forKey: Constants.outdoorsKey) as? Bool ?? true
    appearance = defaults.string(forKey: Constants.appearanceKey).flatMap(Appearance.init) ?? .auto
    showsTerrain = defaults.object(forKey: Constants.terrainKey) as? Bool ?? true
    largeFont = defaults.bool(forKey: Constants.largeFontKey)
    namePlacement = WatchNamePlacement(rawValue: defaults.integer(forKey: Constants.namePlacementKey)) ?? .bottom
    imperialUnits = Self.isImperial
    autoZoom = defaults.object(forKey: Constants.autoZoomKey) as? Bool ?? true
    showsZoomButtons = defaults.bool(forKey: Constants.zoomButtonsKey)
    usesCompass = defaults.object(forKey: Constants.compassKey) as? Bool ?? true
    gpsMode = WatchGpsMode(rawValue: defaults.integer(forKey: Constants.gpsModeKey)) ?? .auto
    super.init()
    powerState.gpsMode = gpsMode
    updateView()
    MWMWatchMap.setImperialUnits(imperialUnits)

    locationManager.delegate = self
    // On foot or on a bike, also when only looking at the map.
    locationManager.activityType = .fitness
    // The system asks after the app's note (RootScreen).
    isAskingLocation = locationManager.authorizationStatus == .notDetermined
    isLocationDenied = Self.isDenied(locationManager.authorizationStatus)
    mayLocate = Self.isAllowed(locationManager.authorizationStatus)
    updateLocating()
    accuracyFollower.onLocation = { [weak self] in self?.didUpdateAccuracy($0) }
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
    let hiking = showsHikingTrails, cycling = showsCyclingTrails, terrain = showsTerrain
    let largeFont = largeFont, namePlacement = namePlacement
    let terrainDirectory = WatchLibrary.terrainDirectory.path
    queue.async { [weak self] in
      let map = MWMWatchMap(scale: scale, language: language)
      map.registerMaps(inDirectory: directory)
      map.registerTerrain(inDirectory: terrainDirectory)
      map.setTrails(hiking: hiking, cycling: cycling)
      map.setTerrain(visible: terrain)
      map.setLargeFont(largeFont)
      map.setNamePlacement(namePlacement)
      core.map = map
      let hasMaps = map.hasCountryMaps
      let mapsCenter = map.countryMapsCenter
      let countryIds = map.countryMapIds
      let versions = map.mapVersions.mapValues(\.int64Value)
      let brokenIds = Set(map.brokenMapIds)
      DispatchQueue.main.async {
        guard let self else { return }
        self.map = map
        self.applyStyle()
        self.updateOuting()
        self.hasMaps = hasMaps
        self.onMapsChanged?(WatchMapCore(map: map, countryIds: countryIds, versions: versions, brokenIds: brokenIds))
        if !self.hasSavedCenter, self.myLocation == nil {
          self.center = mapsCenter
        }
        // An area asked for before the map was there.
        if self.fitted?.isPending == true {
          self.fit()
        }
        self.requestRender()
      }
    }
  }

  func setScreenSize(_ size: CGSize) {
    let sizePx = CGSize(width: (size.width * scale).rounded(), height: (size.height * scale).rounded())
    guard sizePx != self.sizePx else { return }
    self.sizePx = sizePx
    updateOuting()
    updateFreeArea()
    if fitted?.isPending == true {
      fit()
    }
    requestRender()
  }

  /// The finger moved from a point of the screen to another, in points: what was under it stays under it, however the
  /// map is leaned.
  func drag(from: CGPoint, to: CGPoint) {
    guard let map, sizePx.width > 0 else { return }
    stopSlide()
    isDragging = true
    tilePacer.onDrag(at: ProcessInfo.processInfo.systemUptime)
    fitted = nil
    focus = nil
    stopFollowing()
    if offsetGlide == nil {
      centerInMiddle()
    }
    returnToPositionLater()
    let under = coordinate(atPointPx: CGPoint(x: from.x * scale, y: from.y * scale), map: map, camera: camera)
    center = centerShowing(under, at: CGPoint(x: to.x * scale, y: to.y * scale), map: map, camera: camera)
    cameraDidMove()
  }

  /// How the map the user took from the position is shown: turned as it was then, as the phone's, until it follows
  /// again or an area is shown; north up otherwise.
  private var leftView: (heading: Double, centerOffsetPx: CGPoint) = (0, .zero)

  /// The user takes the map: nothing on the screen changes by that itself.
  private func stopFollowing() {
    guard isFollowing else { return }
    let view = navigationView
    isFollowing = false
    leftView = view
  }

  /// Where the center of the map the user took is, from the screen's middle: there, or under the mark while a point is
  /// chosen, so that the crown zooms around it.
  private var restOffsetPx: CGPoint {
    guard isPicking else { return .zero }
    let mark = pickMarkPx
    return CGPoint(x: mark.x - sizePx.width / 2, y: mark.y - sizePx.height / 2)
  }

  /// The map's center is in the screen's middle again (restOffsetPx), what is there staying there.
  private func centerInMiddle() {
    let rest = restOffsetPx
    guard let map, sizePx.width > 0, leftView.centerOffsetPx != rest else { return }
    center = coordinate(atPointPx: CGPoint(x: sizePx.width / 2 + rest.x, y: sizePx.height / 2 + rest.y), map: map,
                        camera: camera)
    leftView.centerOffsetPx = rest
  }

  // MARK: Choosing a point

  /// The middle of what is seen of the map, as the ring of scale's.
  private var pickMarkPx: CGPoint {
    WatchScaleRingRoom(sizePx: sizePx, panelWidth: panelWidth).centerPx
  }

  /// The route's stops, with their names, a point may be chosen on to take them out. Asked for each time: they are
  /// passed on the way.
  var pickStops: () -> [WatchMapBookmark] = { [] }

  /// Where the mark stands on the screen, in points.
  var pickMark: CGPoint {
    let mark = pickMarkPx
    return CGPoint(x: mark.x / scale, y: mark.y / scale)
  }

  /// The map stays as it is, under the mark; a chosen point glides under it, also while the finger moves the map on.
  func startPicking(at coordinate: CLLocationCoordinate2D? = nil) {
    guard let map, sizePx.width > 0, !isPicking else { return }
    stopSlide()
    returnToPosition?.cancel()
    fitted = nil
    focus = nil
    returnsAfterPicking = isFollowing
    stopFollowing()
    let camera = camera
    pick.picked = nil
    isPicking = true
    let core = core
    queue.async { core.map?.resetPick() }
    if let coordinate {
      let point = screenPointPx(of: coordinate, map: map, camera: camera)
      leftView.centerOffsetPx = CGPoint(x: point.x - sizePx.width / 2, y: point.y - sizePx.height / 2)
      center = coordinate
      glideOffset()
    } else {
      centerInMiddle()
    }
    cameraDidMove()
    pickMoved()
  }

  /// The choice is over without a point: the map goes back to the position it followed.
  func cancelPicking() {
    guard isPicking else { return }
    endPicking()
    if returnsAfterPicking {
      showMyPosition()
    } else {
      returnToPositionLater()
    }
  }

  /// The point is chosen: the map stays there, navigating until it comes back by itself.
  func finishPicking() {
    guard isPicking else { return }
    endPicking()
    returnToPositionLater()
  }

  /// Also when something else moves the map: it is shown as that asks.
  private func endPicking() {
    guard isPicking else { return }
    isPicking = false
    offsetGlide?.cancel()
    offsetGlide = nil
    pickTask?.cancel()
    pickTask = nil
    pickSettling?.cancel()
    pickSettling = nil
  }

  private var offsetGlide: Task<Void, Never>?

  /// The map's center goes to its place under the mark.
  private func glideOffset() {
    let from = leftView.centerOffsetPx
    let start = flightStart
    offsetGlide = Task { @MainActor [weak self] in
      while let self, !Task.isCancelled {
        let progress = min(Date.now.timeIntervalSince(start) / Constants.slideSeconds, 1)
        let share = 1 - pow(1 - progress, 3)
        let rest = restOffsetPx
        leftView.centerOffsetPx = CGPoint(x: from.x + (rest.x - from.x) * share, y: from.y + (rest.y - from.y) * share)
        cameraDidMove()
        if progress >= 1 {
          offsetGlide = nil
          pickMoved()
          return
        }
        try? await Task.sleep(for: .milliseconds(16))
      }
    }
  }

  /// The camera moved: what is under the mark is asked again, and once the map stands, it slides to that.
  private func pickMoved() {
    guard isPicking else { return }
    pickSettling?.cancel()
    pickSettling = nil
    refreshPicked()
  }

  /// The frame or the user's position changed: the map stands all the same.
  private func refreshPicked() {
    guard isPicking else { return }
    askPicked()
    if pickSettling == nil {
      settlePick()
    }
  }

  /// At the core's rate.
  private func askPicked() {
    if pickTask == nil {
      let wait = pickedAt + MWMWatchMap.pickStepSeconds - ProcessInfo.processInfo.systemUptime
      pickTask = Task { @MainActor [weak self] in
        if wait > 0 {
          try? await Task.sleep(for: .seconds(wait))
        }
        guard !Task.isCancelled else { return }
        await self?.updatePicked()
        guard !Task.isCancelled else { return }
        self?.pickTask = nil
      }
    }
  }

  private func settlePick() {
    pickSettling = Task { @MainActor [weak self] in
      try? await Task.sleep(for: .seconds(Constants.pickSettleSeconds))
      guard let self, !Task.isCancelled else { return }
      // Their ends begin it again.
      guard !isDragging, zoomAnimation == nil, offsetGlide == nil, slide == nil else {
        pickSettling = nil
        return
      }
      await updatePicked()
      guard !Task.isCancelled, isPicking else { return }
      pickSettling = nil
      if let picked = pick.picked, picked.kind != .point, !isUnderMark(picked.coordinate) {
        WristTaps.click()
        startSlide(to: picked.coordinate)
      }
    }
  }

  private func isUnderMark(_ coordinate: CLLocationCoordinate2D) -> Bool {
    guard let map else { return true }
    let point = screenPointPx(of: coordinate, map: map, camera: camera), mark = pickMarkPx
    return hypot(point.x - mark.x, point.y - mark.y) < 1
  }

  private func updatePicked() async {
    guard isPicking else { return }
    pickedAt = ProcessInfo.processInfo.systemUptime
    let mark = center, zoom = zoom, core = core, stops = pickStops()
    let direction = direction.shown
    let position = shownCoordinate ?? kCLLocationCoordinate2DInvalid
    let picked = await withCheckedContinuation { continuation in
      queue.async {
        continuation.resume(returning: core.map?.pick(at: mark, zoom: zoom, position: position, stops: stops,
                                                      direction: direction))
      }
    }
    guard isPicking, let picked else { return }
    if let shown = pick.picked, shown.kind == picked.kind, shown.name == picked.name, shown.detail == picked.detail,
       shown.coordinate.latitude == picked.coordinate.latitude,
       shown.coordinate.longitude == picked.coordinate.longitude {
      return
    }
    pick.picked = picked
  }

  private var returnToPosition: Task<Void, Never>?

  /// While navigating the map comes back to the position a while after the user moved it, as the phone's
  /// does after 20 s; sooner on a watch, glanced at.
  private func returnToPositionLater() {
    guard isNavigating, !isPicking else { return }
    returnToPosition?.cancel()
    returnToPosition = Task { @MainActor [weak self] in
      try? await Task.sleep(for: .seconds(10))
      guard let self, !Task.isCancelled, isNavigating, !isFollowing, !isPicking else { return }
      showMyPosition()
    }
  }

  /// The zoom the crown turns: the map follows it smoothly (wearable::screen::GlideZoom), with Reduce Motion at once.
  var crownZoom: Double {
    get { zoomEnd }
    set {
      // The crown may tell the zoom it has: not the user's.
      guard newValue != zoomEnd else { return }
      userZooms()
      glideZoom(to: newValue)
    }
  }

  /// The crown clicks this often; the zoom goes on between the clicks too.
  static let crownClickZoom = 0.1

  /// The last click, or the zoom itself where it was not the crown that brought it.
  var crownClick: Double {
    get { abs(lastCrownClick - zoomEnd) < Self.crownClickZoom ? lastCrownClick : zoomEnd }
    set { lastCrownClick = newValue }
  }

  private var lastCrownClick = 0.0

  /// The + button: one level in, smoothly, as the phone's buttons zoom.
  func zoomIn() {
    userZooms()
    animateZoom(to: min(zoomEnd.rounded() + 1, MWMWatchMap.maxZoom))
  }

  /// The − button: one level out.
  func zoomOut() {
    userZooms()
    animateZoom(to: max(zoomEnd.rounded() - 1, MWMWatchMap.minZoom))
  }

  /// A double tap at a point of the screen, in points, toggles the two zooms (wearable::screen::GetDoubleTapZoom), as
  /// on Wear OS: in, the tapped point in the middle, as after a drag (navigating, the map comes back by itself); out,
  /// around the position, or to the overview of a route shown and not followed here.
  func doubleTap(at point: CGPoint) {
    userZooms()
    let from = zoomEnd
    let target = MWMWatchMap.doubleTapZoom(from: from, isRouteWhole: shownRoute != nil && fitted != nil)
    if isPicking, target <= from {
      // Around the mark.
      fitted = nil
    } else if target > from {
      fitted = nil
      if let map, sizePx.width > 0 {
        let camera = camera
        let coordinate = coordinate(atPointPx: CGPoint(x: point.x * scale, y: point.y * scale), map: map, camera: camera)
        animateZoom(to: target, center: coordinate)
        returnToPositionLater()
        return
      }
    } else if let shownRoute {
      showRoute(shownRoute)
      return
    } else if myLocation != nil {
      showMyPosition()
    } else {
      fitted = nil
    }
    animateZoom(to: target)
  }

  /// The route on the map not followed here (one not started, or the phone's), for the double tap's overview.
  private var shownRoute: [(Double, Double)]?
  /// Its chosen start and its stops.
  private var routePoints = [(Double, Double)]()
  private var otherWays = [WatchOtherWay]()

  /// When the user zoomed last, by whatever means: the auto zoom waits (wearable::screen::GetAutoZoom).
  private var zoomedAt: TimeInterval = -.greatestFiniteMagnitude

  private func userZooms() {
    zoomedAt = ProcessInfo.processInfo.systemUptime
    scaleRing.aim()
    if scaleRing.drawing == nil {
      // At the last zoom too, where nothing else moves.
      updateLayer()
    }
  }

  /// The way's name gave way to the direction's marks.
  private var isWayNameMoved = false

  /// The core's place for the way's name by the position, or the same on its other side, points of the screen. None
  /// over a card that came on the way: what is behind the position is looked at then, or it has no room.
  private func ownWayNameFrame(isOtherSide: Bool = false) -> CGRect? {
    guard !isPositionOverCard, let mark = layer.position?.point, let name = layer.frame?.labels.wayName else { return nil }
    let size = CGSize(width: name.sizePx.width / scale, height: name.sizePx.height / scale)
    let down = (isOtherSide ? -name.centerPx.y : name.centerPx.y) / scale
    return CGRect(x: mark.x + name.centerPx.x / scale - size.width / 2, y: mark.y + down - size.height / 2,
                  width: size.width, height: size.height)
  }

  /// The way's name gives way to the direction's marks and distance: to the other side of the position, where it is
  /// whole, or it is not shown. It comes back once its own place is free with room to spare, not to jump there and back.
  /// As LabelPainter.placeWayName on Wear OS.
  private func placeWayName() {
    var frame = ownWayNameFrame()
    if let own = frame {
      let taken = direction.frames
      let spare = isWayNameMoved ? own.height / 2 : 0
      isWayNameMoved = taken.contains { $0.insetBy(dx: -spare, dy: -spare).intersects(own) }
      if isWayNameMoved {
        frame = ownWayNameFrame(isOtherSide: true).flatMap { other in
          let toPixels = CGAffineTransform(scaleX: scale, y: scale)
          let isFree = isNameWhole(other.applying(toPixels)) && !taken.contains { $0.intersects(other) }
          return isFree ? other : nil
        }
      }
    } else {
      isWayNameMoved = false
    }
    if frame != layer.wayNameFrame {
      layer.wayNameFrame = frame
    }
  }

  /// Around the followed position, once the map is moved around the middle of what is seen of it.
  private func updateScaleRing(_ camera: MapCamera, map: MWMWatchMap) {
    guard scaleRing.isShown else { return }
    var controls = controlsPx
    let center: CLLocationCoordinate2D, room: WatchScaleRingRoom
    if isFollowing, let position = shownPosition ?? shownCoordinate {
      center = position
      room = WatchScaleRingRoom(sizePx: sizePx, panelWidth: panelWidth,
                                followedPx: screenPointPx(of: position, map: map, camera: camera))
    } else {
      room = WatchScaleRingRoom(sizePx: sizePx, panelWidth: panelWidth)
      center = coordinate(atPointPx: room.centerPx, map: map, camera: camera)
      if let mark = layer.position?.point {
        // Its text keeps off the position too, which is not in the ring's middle here.
        let reach = Constants.positionReach
        controls += pixels(of: [CGRect(x: mark.x - reach, y: mark.y - reach, width: 2 * reach, height: 2 * reach)])
      }
    }
    if let text = direction.textFrame {
      controls += pixels(of: [text])
    }
    if let name = layer.wayNameFrame {
      // The way's name stays by the position: the ring's text keeps off it as off a control.
      controls += pixels(of: [name])
    }
    scaleRing.update(metersPerPx: map.metersPerPx(latitude: center.latitude, zoom: camera.zoom), room: room,
                     camera: camera, sizePx: sizePx, controls: controls, scale: scale)
  }

  private var zoomAnimation: Task<Void, Never>? {
    didSet { isZoomGliding = false }
  }

  private var zoomTarget = 0.0 {
    didSet {
      guard zoomTarget != oldValue || zoomAnimation == nil else { return }
      tilePacer.onZoom(at: ProcessInfo.processInfo.systemUptime)
      map?.interruptTiles()
    }
  }

  /// The zoom the map goes to: where the animation or the crown's glide ends while one runs.
  private var zoomEnd: Double { zoomAnimation == nil ? zoom : zoomTarget }
  /// The center it goes to with the zoom.
  private var zoomCenter: CLLocationCoordinate2D?
  /// The running animation follows the crown.
  private var isZoomGliding = false

  /// After the crown, which goes on turning meanwhile.
  private func glideZoom(to target: Double) {
    zoomTarget = target
    zoomCenter = nil
    guard fliesCamera else {
      zoomAnimation?.cancel()
      zoomAnimation = nil
      zoom = target
      return
    }
    guard !isZoomGliding else { return }
    zoomAnimation?.cancel()
    zoomAnimation = Task { @MainActor [weak self] in
      var last = ProcessInfo.processInfo.systemUptime - Constants.animationStep
      while let self, !Task.isCancelled {
        let now = ProcessInfo.processInfo.systemUptime
        zoom = MWMWatchMap.glideZoom(from: zoom, to: zoomTarget, seconds: now - last)
        last = now
        if zoom == zoomTarget {
          zoomAnimation = nil
          pickMoved()
          break
        }
        try? await Task.sleep(for: .seconds(Constants.animationStep))
      }
    }
    isZoomGliding = true
  }

  /// Smoothly, as the phone's buttons zoom: frames come as fast as they are drawn, with the tiles of the
  /// zooms around until the new ones are ready.
  /// With `center`, the map moves there meanwhile.
  private func animateZoom(to target: Double, center centerTarget: CLLocationCoordinate2D? = nil) {
    zoomAnimation?.cancel()
    zoomTarget = target
    zoomCenter = centerTarget
    let from = zoom
    if centerTarget != nil {
      stopSlide()
      stopFollowing()
      centerInMiddle()
    }
    let fromCenter = center
    let duration = 0.3
    let start = flightStart
    zoomAnimation = Task { @MainActor [weak self] in
      while let self, !Task.isCancelled {
        let progress = min(Date.now.timeIntervalSince(start) / duration, 1)
        // Ease out, as the system's animations.
        let share = 1 - pow(1 - progress, 3)
        zoom = from + (target - from) * share
        // Unless the finger or the position button took the map meanwhile.
        if let centerTarget, !isDragging, !isFollowing {
          let latitude = fromCenter.latitude + (centerTarget.latitude - fromCenter.latitude) * share
          let longitude = fromCenter.longitude + (centerTarget.longitude - fromCenter.longitude) * share
          center = CLLocationCoordinate2D(latitude: latitude, longitude: longitude)
        }
        if progress >= 1 {
          zoomAnimation = nil
          pickMoved()
          break
        }
        try? await Task.sleep(for: .milliseconds(16))
      }
    }
  }

  /// Back to the position, the map following it: gliding there on a bright screen, as the phone's camera.
  func showMyPosition() {
    endPicking()
    stopSlide()
    fitted = nil
    focus = nil
    let from = camera
    isFollowing = true
    returning = nil
    guard let target = shownPosition ?? shownCoordinate else { return }
    let minZoom = isOuting ? MWMWatchMap.guidedZoom(isBicycle: zoomsAsBicycle, speed: speed) : Constants.myPositionZoom
    // Zoomed out for a stop asked about, it stays, the wrist down and up again too.
    if zoom < minZoom, zoomBeforeAsked == nil {
      animateZoom(to: minZoom)
    }
    if fliesCamera, let map, sizePx.width > 0 {
      let point = screenPointPx(of: target, map: map, camera: from)
      let screens = hypot(point.x - sizePx.width / 2 - from.centerOffsetPx.x,
                          point.y - sizePx.height / 2 - from.centerOffsetPx.y) /
        min(sizePx.width, sizePx.height)
      let seconds = max(Constants.returnMinSeconds, screens / Constants.returnScreensPerSecond)
      if seconds <= Constants.returnMaxSeconds {
        returning = Returning(from: from, start: ProcessInfo.processInfo.systemUptime, seconds: seconds)
        startAnimating()
        return
      }
    }
    center = target
    requestRender()
  }

  /// A recovered workout goes on: the map follows the position at once, at the last position of its journal until the
  /// first fix comes, not at a spot saved earlier (C0-4), as MapModel.followFrom on Wear OS.
  func follow(from coordinate: CLLocationCoordinate2D) {
    guard myLocation == nil else {
      showMyPosition()
      return
    }
    endPicking()
    stopSlide()
    resumedAt = coordinate
    updateOuting()
    returning = nil
    center = coordinate
    zoom = max(zoom, Constants.myPositionZoom)
    isFollowing = true
    requestRender()
  }

  /// Shows the point at a street zoom.
  func show(_ coordinate: CLLocationCoordinate2D) {
    endPicking()
    stopSlide()
    fitted = nil
    isFollowing = false
    center = coordinate
    zoom = max(zoom, Constants.myPositionZoom)
    requestRender()
    saveState()
  }

  /// As the user had it before a route was shown whole.
  func show(_ coordinate: CLLocationCoordinate2D, zoom: Double) {
    show(coordinate)
    self.zoom = zoom
    requestRender()
    saveState()
  }

  /// The map's one slide: to where its center goes, a new one in place of the one going on. Two at once would add up.
  private var slide: (end: CLLocationCoordinate2D, task: Task<Void, Never>)?

  /// Slides the map smoothly, as a drag would move it, until its center is there: the last frame follows and new ones
  /// come at the drag's rate.
  private func startSlide(to end: CLLocationCoordinate2D, waitsForCard: Bool = false) {
    stopSlide()
    returnToPositionLater()
    let task = Task { [weak self] in
      if waitsForCard {
        try? await Task.sleep(for: .seconds(Constants.cardLayoutSeconds))
      }
      let start = self?.flightStart ?? .now
      let from = self?.center ?? end
      let fromOffset = self?.leftView.centerOffsetPx ?? .zero
      let toOffset = self?.restOffsetPx ?? .zero
      while let self, !Task.isCancelled {
        let progress = min(Date.now.timeIntervalSince(start) / Constants.slideSeconds, 1)
        // Ease out, as the system's animations and the zoom's.
        let share = 1 - pow(1 - progress, 3)
        isDragging = true
        center = CLLocationCoordinate2D(latitude: from.latitude + (end.latitude - from.latitude) * share,
                                        longitude: from.longitude + (end.longitude - from.longitude) * share)
        // From the followed position's place, low on an outing, to the middle.
        leftView.centerOffsetPx = CGPoint(x: fromOffset.x + (toOffset.x - fromOffset.x) * share,
                                          y: fromOffset.y + (toOffset.y - fromOffset.y) * share)
        cameraDidMove()
        if progress >= 1 {
          slide = nil
          endDrag()
          return
        }
        try? await Task.sleep(for: .milliseconds(16))
      }
    }
    slide = (end, task)
  }

  /// The map stays where the slide has brought it: something else moves it now.
  private func stopSlide() {
    guard let slide else { return }
    slide.task.cancel()
    self.slide = nil
    isDragging = false
  }

  /// Where the point of the map is on the screen now, in points: marks over the map follow its moves.
  func screenPoint(of coordinate: CLLocationCoordinate2D) -> CGPoint? {
    guard let map, sizePx.width > 0 else { return nil }
    let point = screenPointPx(of: coordinate, map: map, camera: camera)
    return CGPoint(x: point.x / scale, y: point.y / scale)
  }

  private func screenPointPx(of coordinate: CLLocationCoordinate2D, map: MWMWatchMap,
                             camera: MapCamera) -> CGPoint {
    map.point(at: coordinate, center: camera.center, zoom: camera.zoom, heading: camera.heading,
              centerOffsetPx: camera.centerOffsetPx, tilt: camera.tilt, sizePx: sizePx)
  }

  private func framePointPx(of coordinate: CLLocationCoordinate2D, map: MWMWatchMap, frame: MapLayer.Frame) -> CGPoint {
    let shown = frame.camera
    return map.point(at: coordinate, center: shown.center, zoom: shown.zoom, heading: shown.heading,
                     centerOffsetPx: shown.centerOffsetPx, tilt: 0, sizePx: frame.sizePx)
  }

  /// The point of the map under a point of the screen.
  private func coordinate(atPointPx point: CGPoint, map: MWMWatchMap, camera: MapCamera) -> CLLocationCoordinate2D {
    map.coordinate(atPoint: point, center: camera.center, zoom: camera.zoom, heading: camera.heading,
                   centerOffsetPx: camera.centerOffsetPx, tilt: camera.tilt, sizePx: sizePx)
  }

  /// Brings the point to the screen's middle smoothly; the selected one over the card that comes with it.
  func slide(to coordinate: CLLocationCoordinate2D) {
    guard let map, sizePx.width > 0 else { return }
    fitted = nil
    stopFollowing()
    startSlide(to: centerShowing(coordinate, at: CGPoint(x: sizePx.width / 2, y: sizePx.height / 2), map: map,
                                 camera: slidCamera),
               waitsForCard: true)
    // The card may be laid out already.
    keepFocusClear(waitsForCard: true)
  }

  /// Brings what is under a point of the screen, in points, under the mark.
  func pick(atScreenPoint point: CGPoint) {
    guard isPicking, let map, sizePx.width > 0 else { return }
    startSlide(to: coordinate(atPointPx: CGPoint(x: point.x * scale, y: point.y * scale), map: map, camera: camera))
  }

  /// The camera a slide ends with: turned as now, its center in the screen's middle.
  private var slidCamera: MapCamera {
    var camera = camera
    camera.center = slide?.end ?? camera.center
    camera.centerOffsetPx = restOffsetPx
    return camera
  }

  /// The map's center that brings the point to the one of the screen, in pixels, the map leaned as it is: moved over its
  /// flat ground.
  private func centerShowing(_ coordinate: CLLocationCoordinate2D, at pointPx: CGPoint, map: MWMWatchMap,
                             camera: MapCamera) -> CLLocationCoordinate2D {
    var flat = camera
    flat.tilt = 0
    let from = screenPointPx(of: coordinate, map: map, camera: flat)
    let under = self.coordinate(atPointPx: pointPx, map: map, camera: camera)
    let to = screenPointPx(of: under, map: map, camera: flat)
    return map.center(byDragging: camera.center, zoom: camera.zoom, heading: camera.heading,
                      deltaPx: CGPoint(x: to.x - from.x, y: to.y - from.y))
  }

  /// The middle of the map's view, in points.
  var screenCenter: CGPoint {
    CGPoint(x: sizePx.width / scale / 2, y: sizePx.height / scale / 2)
  }

  /// Shows a route whole, its ends (the first and the last point), its chosen start and its stops clear of the controls
  /// over the map (wearable::screen::FitOnScreen), also when they change right after (a route's buttons come with its
  /// overview).
  func showRoute(_ latLons: [(Double, Double)]) {
    guard let first = latLons.first, let last = latLons.last else { return }
    show(latLons, marks: [first, last] + routePoints)
  }

  func showWholeRoute() {
    guard let shownRoute, let first = shownRoute.first, let last = shownRoute.last else { return }
    show(shownRoute + otherWays.flatMap { WatchPolyline(coordinates: $0.latLons).latLons },
         marks: [first, last] + routePoints)
  }

  /// Those of the planned route, shown whole with it unless the user moved the map since.
  func setOtherWays(_ ways: [WatchOtherWay]) {
    guard !ways.isEmpty || !otherWays.isEmpty else { return }
    otherWays = ways
    let core = core
    queue.async { core.map?.setOtherWays(ways, labels: ways.map(\.label)) }
    keepOtherWaysClear()
    if !ways.isEmpty, fitted != nil {
      showWholeRoute()
    }
    requestRender()
  }

  /// Their labels, of the controls.
  private func keepOtherWaysClear() {
    guard !otherWays.isEmpty, sizePx.width > 0 else { return }
    let core = core, controls = controlsPx, size = sizePx, scale = scale
    queue.async { core.map?.setOtherWaysControls(controls, sizePx: size, pxPerPoint: scale) }
  }

  /// The points of a route being built: one move of the map, the line comes where they are. Empty once it is built or
  /// not to be: without a line the map goes back to following, unless the user moved it.
  func setPlanned(_ points: [CLLocationCoordinate2D], isWhole: Bool) {
    if !points.isEmpty, isWhole {
      followsAfterPlan = isFollowing || followsAfterPlan
      let latLons = points.map { ($0.latitude, $0.longitude) }
      show(latLons, marks: latLons)
      return
    }
    if points.isEmpty, followsAfterPlan, shownRoute == nil, fitted != nil {
      showMyPosition()
    }
    followsAfterPlan = false
  }

  /// Shows bookmarks, a track or a trail whole, all of it clear of the controls (review 6 P1-8).
  func show(_ latLons: [(Double, Double)]) {
    show(latLons, marks: [])
  }

  private func show(_ latLons: [(Double, Double)], marks: [(Double, Double)]) {
    guard !latLons.isEmpty else { return }
    endPicking()
    stopSlide()
    let lats = latLons.map(\.0), lons = latLons.map(\.1)
    fitted = Fitted(southWest: CLLocationCoordinate2D(latitude: lats.min()!, longitude: lons.min()!),
                    northEast: CLLocationCoordinate2D(latitude: lats.max()!, longitude: lons.max()!),
                    marks: marks.flatMap { [$0.0, $0.1] }, shownAt: ProcessInfo.processInfo.systemUptime,
                    fitAt: ProcessInfo.processInfo.systemUptime)
    focus = nil
    isFollowing = false
    fit()
  }

  /// Before the map has its size and the controls have been laid out, the fit waits and is made once they are
  /// (review 6 P1-9); the 1 s within which the controls fit it again starts then.
  private func fit() {
    guard let map, var fitted, sizePx.width > 0, hasControls else { return }
    if fitted.isPending {
      fitted.isPending = false
      fitted.shownAt = ProcessInfo.processInfo.systemUptime
      fitted.fitAt = fitted.shownAt
      self.fitted = fitted
    }
    let camera = map.fit(southWest: fitted.southWest, northEast: fitted.northEast,
                         marks: fitted.marks.map { NSNumber(value: $0) }, controls: controlsPx,
                         freeAreaPx: freeAreaPx, sizePx: sizePx, pxPerPoint: scale, isOuting: isOuting,
                         isBicycle: zoomsAsBicycle, tiltSetting: tiltSetting)
    isFitting = true
    center = camera.center
    zoom = camera.zoom
    isFitting = false
    requestRender()
    saveState()
  }

  // MARK: - What lies over the map

  /// The frames of what lies over the map, in points of the screen: what must stay seen keeps clear of them
  /// (wearable::screen::Screen).
  private var controlFrames: [CGRect] = []
  /// The controls were laid out at least once.
  private var hasControls = false

  private struct Fitted {
    var southWest: CLLocationCoordinate2D
    var northEast: CLLocationCoordinate2D
    /// Of a route, latitudes and longitudes: kept clear of the controls.
    var marks: [Double]
    var shownAt: TimeInterval
    /// Fitted last: a layout still going on fits it again within a second, up to 3 s after it was shown.
    var fitAt: TimeInterval
    /// Not made yet: the map has no size or the controls are not laid out.
    var isPending = true
  }

  /// The area last shown whole, until the map is moved or zoomed: shown again when the controls change right after,
  /// never later (wearable::screen::FollowsControls).
  private var fitted: Fitted?
  /// The map followed the user before it showed the points of a route being built (setPlanned).
  private var followsAfterPlan = false
  private var isFitting = false
  /// The selected place or the pin, until the user moves the map: clear of the controls that come with it.
  private var focus: (coordinate: CLLocationCoordinate2D, movesLeast: Bool, setAt: TimeInterval)?

  /// Whether a place's name is seen whole there on the screen, in pixels, or hidden: beside the panel and under the
  /// clock, the band of the controls over the whole top; not under the position's mark or the minimal panel.
  func isNameWhole(_ rectPx: CGRect) -> Bool {
    if let point = layer.position?.point,
       !MWMWatchMap.isName(rectPx, clearOf: CGPoint(x: point.x * scale, y: point.y * scale),
                           radiusPx: Constants.positionReach * scale) {
      return false
    }
    if let frame = minimalPanelFrame,
       !MWMWatchMap.isName(rectPx, clearOf: CGPoint(x: frame.midX * scale, y: frame.midY * scale),
                           radiusPx: frame.width / 2 * scale) {
      return false
    }
    let clock = controlFrames.filter { $0.minY <= 0 && $0.width * scale >= sizePx.width }.map(\.maxY).max() ?? 0
    return MWMWatchMap.isNameWhole(rectPx, sizePx: sizePx, panelPx: sizePx.width * panelWidth, clockPx: clock * scale)
  }

  func setControlFrames(_ frames: [CGRect]) {
    let isFirst = !hasControls
    hasControls = true
    guard isFirst || frames != controlFrames else { return }
    controlFrames = frames
    updateFreeArea()
    let now = ProcessInfo.processInfo.systemUptime
    if fitted?.isPending == true {
      fit()
    } else if var fitted, mayFitAgain {
      // A layout still going on gets its time: the window starts again, within the cap.
      fitted.fitAt = now
      self.fitted = fitted
      fit()
    } else if let focus,
              MWMWatchMap.followsControls(secondsAfterFit: now - focus.setAt, secondsAfterShown: now - focus.setAt) {
      keepFocusClear()
    }
  }

  /// The area last shown goes on after the controls (wearable::screen::FollowsControls).
  private var mayFitAgain: Bool {
    guard let fitted else { return false }
    let now = ProcessInfo.processInfo.systemUptime
    return fitted.isPending
      || MWMWatchMap.followsControls(secondsAfterFit: now - fitted.fitAt, secondsAfterShown: now - fitted.shownAt)
  }

  /// `movesLeast`: points are put one after another, the map stays where the user has it as far as it can.
  func setFocus(_ coordinate: CLLocationCoordinate2D?, movesLeast: Bool = false) {
    stopSlide()
    focus = coordinate.map { ($0, movesLeast, ProcessInfo.processInfo.systemUptime) }
    if coordinate != nil {
      fitted = nil
    }
    keepFocusClear(waitsForCard: true)
  }

  /// The largest rectangle clear of the controls, in pixels: its search is long, so it is found when the controls or
  /// the screen change and kept.
  private var freeAreaPx = CGRect.zero

  private func updateFreeArea() {
    guard sizePx.width > 0 else { return }
    let dial = findZoomDial()
    if dial != zoomDial {
      zoomDial = dial
    }
    if dial == nil, isZoomDialOpen {
      // Something came in their place. The rest again, by its change.
      isZoomDialOpen = false
      return
    }
    freeAreaPx = MWMWatchMap.freeArea(controls: controlsPx, sizePx: sizePx, pxPerPoint: scale)
    keepOtherWaysClear()
  }

  /// Under "my position", which is in the bar at the top.
  private func findZoomDial() -> SpeedDialPlaces? {
    guard showsZoomButtons, let bar = controlFrames.filter({ $0.minY <= 0 && $0.width * scale >= sizePx.width })
      .map(\.maxY).max()
    else { return nil }
    let target = SpeedDialPlaces.step
    let beside = CGPoint(x: sizePx.width - target / 2 * scale, y: (bar - target / 2) * scale)
    let dial = MWMWatchMap.zoomDial(controls: pixels(of: controlFrames), sizePx: sizePx, pxPerPoint: scale,
                                    besidePx: beside, targetPx: target * scale, circlePx: MapCircleStyle.size * scale,
                                    ownPlacePx: ownPlacePx)
    guard dial.hasRoom else { return nil }
    let place = { [scale] (button: WatchRoundButton) in
      SpeedDialPlaces.Place(center: CGPoint(x: button.target.x / scale, y: button.target.y / scale), hasWord: false,
                            shift: (button.circle.x - button.target.x) / scale)
    }
    return SpeedDialPlaces(main: place(dial.main), actions: [place(dial.zoomIn), place(dial.zoomOut)])
  }

  /// What is drawn of the zoom button, with its + and - while they are open.
  var zoomFrames: [CGRect] {
    guard let zoomDial else { return [] }
    let size = MapCircleStyle.size
    return ([zoomDial.main] + (isZoomDialOpen ? zoomDial.actions : [])).map {
      CGRect(x: $0.center.x + $0.shift - size / 2, y: $0.center.y - size / 2, width: size, height: size)
    }
  }

  /// The controls' frames in pixels, four numbers each: left, top, right, bottom; the zoom button among them.
  private var controlsPx: [NSNumber] {
    pixels(of: controlFrames + zoomFrames)
  }

  /// What the marks of the direction to a point keep off.
  private var directionControlsPx: [NSNumber] {
    pixels(of: controlFrames + zoomFrames)
  }

  private func pixels(of frames: [CGRect]) -> [NSNumber] {
    frames.flatMap { [$0.minX, $0.minY, $0.maxX, $0.maxY] }.map { NSNumber(value: $0 * scale) }
  }

  /// The focus comes clear of the controls when it is not, the map sliding as a drag would. While it slides already,
  /// where it goes is what is to be clear: the card that comes meanwhile turns the slide, not a second one after it.
  private func keepFocusClear(waitsForCard: Bool = false) {
    guard let focus, let map, sizePx.width > 0 else { return }
    let point = screenPointPx(of: focus.coordinate, map: map, camera: slide == nil ? camera : slidCamera)
    let move = focus.movesLeast
      ? MWMWatchMap.leastMove(of: point, controls: controlsPx, sizePx: sizePx, pxPerPoint: scale)
      : MWMWatchMap.move(of: point, controls: controlsPx, freeAreaPx: freeAreaPx, sizePx: sizePx, pxPerPoint: scale)
    guard move != .zero else { return }
    stopFollowing()
    startSlide(to: centerShowing(focus.coordinate, at: CGPoint(x: point.x + move.x, y: point.y + move.y), map: map,
                                 camera: slidCamera),
               waitsForCard: waitsForCard)
  }

  /// The finger is lifted: the frame is drawn for where the map stopped.
  func endDrag() {
    isDragging = false
    pickMoved()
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

  func hideDirection(_ isHidden: Bool) {
    guard direction.isHidden != isHidden else { return }
    direction.isHidden = isHidden
    updateLayer()
  }

  /// The direction to this point, or none.
  func setDirection(to target: CLLocationCoordinate2D?, name: String = "") {
    if let target {
      direction.set(target, name: name)
    } else {
      direction.clear()
    }
    updateLayer()
  }

  /// The approach to the route's start, apart from the route.
  func setApproach(_ polyline: WatchPolyline?) {
    let latLons = polyline?.coordinates
    let core = core
    queue.async { core.map?.setApproachLatLons(latLons) }
    requestRender()
  }

  /// `breaks` of a way back: drawn as an approach (WatchRouter.wayBackBreaks); the segments over the `ground` dashed;
  /// `name` of a trail or a track; `points`, its chosen start and its stops. A new one is shown whole unless it is the
  /// route the user changed (`isWhole`).
  func setRoute(_ state: WatchRouteState, breaks: [Double], ground: [NSNumber], name: String,
                points: [CLLocationCoordinate2D], isNew: Bool, isWhole: Bool) {
    let latLons = state.polyline?.coordinates
    let meters = breaks.map { NSNumber(value: $0) }
    let core = core
    queue.async { core.map?.setRouteLatLons(latLons, breaks: meters, ground: ground, name: name) }
    let startsNavigation = state.isNavigating && !isNavigating
    shownRoute = state.isNavigating ? nil : state.polyline?.latLons
    routePoints = points.map { ($0.latitude, $0.longitude) }
    if state.isNavigating != isNavigating {
      glideInPlace()
    }
    isNavigating = state.isNavigating
    updateDirection()
    updateMapHeading(force: true)
    moveShown()
    if startsNavigation {
      // The phone's route tells its way of travel, the watch's own its navigator (setBicycle).
      if state.routerType != nil {
        zoomsAsBicycle = state.routeType != .pedestrian
      }
      isNorthUpNavigating = false
      showMyPosition()
    } else if isNew, !state.isNavigating, let polyline = state.polyline {
      if isWhole {
        showRoute(polyline.latLons)
      } else {
        // What was shown whole is not this one.
        fitted = nil
      }
    }
    requestRender()
  }

  /// The marks dropped on the outing.
  func setOutingMarks(_ marks: [WatchMark]) {
    let latLons = WatchPolyline(latLons: marks.map { ($0.coordinate.latitude, $0.coordinate.longitude) }).coordinates
    let core = core
    queue.async { core.map?.setOutingMarksLatLons(latLons) }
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

  /// The regions of the maps on the watch, shown zoomed out.
  func setRegions(_ rings: [Data]) {
    let core = core
    queue.async { core.map?.setRegions(rings) }
    requestRender()
  }

  /// The stops of the route, numbered in their order as on the phone, its start when it is not the user and its finish
  /// while it waits for a start; the `planned` one has the flag before its route is built.
  func setStops(_ coordinates: [CLLocationCoordinate2D], start: CLLocationCoordinate2D?,
                finish: CLLocationCoordinate2D?, planned: CLLocationCoordinate2D?, wasStartMarked: Bool) {
    // The phone's colors of intermediate and start route points.
    let startColor: UInt32 = 0xFF1E_96F0
    let finishColor: UInt32 = 0xFF4C_AF50
    stopMarks = coordinates.enumerated().map {
      WatchMapBookmark(coordinate: $1, argb: Navigator.stopArgb,
                       name: WatchLists.letter(ofStop: UInt($0), isStartMarked: start != nil || wasStartMarked),
                       routePoint: true)
    } + [start.map { WatchMapBookmark(coordinate: $0, argb: startColor, name: "A", routePoint: true) },
         finish.map { WatchMapBookmark(coordinate: $0, argb: finishColor, name: "B", routePoint: true) },
         planned.map {
           WatchMapBookmark(coordinate: $0, argb: finishColor, name: "", routePoint: true, shape: .finish)
         }].compactMap { $0 }
    updateTracks()
  }

  /// The letters of a route by points and the legs between them.
  func setDraft(marks: [WatchDraftMark], lines: [WatchDraftLine]) {
    guard !marks.isEmpty || !draftMarks.isEmpty else { return }
    draftMarks = marks.map {
      let mark = WatchMapBookmark(coordinate: $0.coordinate, argb: Navigator.stopArgb, name: $0.letter, routePoint: true)
      mark.isChosen = $0.isChosen
      return mark
    }
    let core = core
    queue.async { core.map?.setDraft(lines) }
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

    /// On its icon, not within the fingertip a long tap allows (our choice: about the icon's half).
    var touchedPlace: WatchPlace? {
      placeDistanceMeters <= radiusMeters * 0.35 ? place : nil
    }

    func meters(ofPoints points: CGFloat) -> Double {
      radiusMeters * points / fingertip
    }
  }

  private static let fingertip: CGFloat = 22

  /// A tap there is on the direction's mark: on its point, or at the edge of the map.
  func isOnDirectionMark(_ point: CGPoint) -> Bool {
    direction.isTapped(at: point, radius: Self.fingertip)
  }

  /// The number of the other way a tap there means, by its label or its line.
  func otherWay(atScreenPoint point: CGPoint) async -> Int? {
    guard !otherWays.isEmpty, let map, let frame = layer.frame else { return nil }
    let camera = camera, core = core
    let coordinate = coordinate(atPointPx: CGPoint(x: point.x * scale, y: point.y * scale), map: map, camera: camera)
    let framePointPx = framePointPx(of: coordinate, map: map, frame: frame)
    let radiusPx = Self.fingertip * scale * pow(2, frame.camera.zoom - camera.zoom)
    return await withCheckedContinuation { continuation in
      queue.async {
        continuation.resume(returning: core.map?.otherWay(atPoint: framePointPx, radiusPx: radiusPx)?.intValue)
      }
    }
  }

  func tap(atScreenPoint point: CGPoint) async -> Tap? {
    guard let map, sizePx.width > 0 else { return nil }
    let camera = camera, core = core
    // A fingertip around the point: lines are thin on a watch.
    let radiusPx = Self.fingertip * scale
    let pointPx = CGPoint(x: point.x * scale, y: point.y * scale)
    let coordinate = coordinate(atPointPx: pointPx, map: map, camera: camera)
    // On the map leaned back it is longer ahead than across.
    let radius = [CGPoint(x: pointPx.x + radiusPx, y: pointPx.y), CGPoint(x: pointPx.x, y: pointPx.y - radiusPx)].map {
      let edge = self.coordinate(atPointPx: $0, map: map, camera: camera)
      return CLLocation(latitude: coordinate.latitude, longitude: coordinate.longitude)
        .distance(from: CLLocation(latitude: edge.latitude, longitude: edge.longitude))
    }.max()!
    guard let frame = layer.frame else {
      return Tap(coordinate: coordinate, radiusMeters: radius, place: nil)
    }
    // The labels are those of the last frame, in its pixels.
    let framePointPx = framePointPx(of: coordinate, map: map, frame: frame)
    let frameRadiusPx = radiusPx * pow(2, frame.camera.zoom - camera.zoom)
    let place = await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: core.map?.place(atPoint: framePointPx, radiusPx: frameRadiusPx)) }
    }
    return Tap(coordinate: coordinate, radiusMeters: radius, place: place,
               placeDistanceMeters: radius * Double(place?.distancePx ?? 0) / frameRadiusPx)
  }

  /// What the place page tells about the object, nil for a mark of the user.
  /// Meters above the sea there, from the terrain files.
  /// What an outing of the history is called (the core's rule, as on Wear OS): its own name when it tells something,
  /// else the place nearest its start; empty where neither.
  func outingName(_ name: String, start: (Double, Double)?) async -> String {
    guard let start else { return name }
    let core = core
    return await withCheckedContinuation { continuation in
      queue.async {
        continuation.resume(returning: core.map?.outingName(name, latitude: start.0, longitude: start.1) ?? name)
      }
    }
  }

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
    let bookmarks = collectionBookmarks + stopMarks + draftMarks + [selectionMark].compactMap { $0 }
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

  /// The view by the setting; automatic, dark while the sun is down at the user's place. Asked again once, when it next
  /// rises or sets, also without a new position.
  private func updateView() {
    let place = myLocation?.coordinate ?? lastPlace ?? (hasSavedCenter ? center : nil)
    viewPlace = place
    let current = MWMWatchMap.currentView(appearance.core, at: place ?? kCLLocationCoordinate2DInvalid)
    if view != current.view {
      view = current.view
    }
    viewCheck?.cancel()
    guard current.secondsToNext > 0 else { return }
    viewCheck = Task { @MainActor [weak self] in
      try? await Task.sleep(for: .seconds(current.secondsToNext))
      guard !Task.isCancelled else { return }
      self?.applyStyle()
    }
  }

  /// The first position, or one far from where the sun was asked of: it rises and sets at another time there, four
  /// minutes apart for a degree along the equator.
  private func isFarFromViewPlace(_ place: CLLocationCoordinate2D) -> Bool {
    guard let viewPlace else { return true }
    return abs(viewPlace.latitude - place.latitude) > 1 || abs(viewPlace.longitude - place.longitude) > 1
  }

  private func applyStyle() {
    updateView()
    guard map != nil else { return }
    let newView = view, outdoors = isOutdoors
    guard appliedStyle?.outdoors != outdoors || appliedStyle?.view != newView else { return }
    // Changed out of sight: the map of the other view is not to be seen as the screen is back.
    if !powerState.isVisible {
      layer.frame = nil
    }
    appliedStyle = (outdoors, newView)
    let core = core
    queue.async { core.map?.setStyle(outdoors: outdoors, view: newView) }
    requestRender()
  }

  // MARK: - Map files

  /// Moves a received map into the maps directory, replacing an older one, and shows it.
  func installMap(from url: URL, id: String, completion: @escaping @MainActor () -> Void) {
    let destination = WatchLibrary.mapURL(id: id)
    let core = core, logger = logger
    queue.async { [weak self] in
      // Installed already (a second event for one file): the map stays (review 9).
      guard FileManager.default.fileExists(atPath: url.path) else { return }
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
      let brokenIds = Set(map?.brokenMapIds ?? [])
      DispatchQueue.main.async {
        self?.mapsDidChange(hasMaps: hasMaps, countryIds: countryIds, versions: versions, brokenIds: brokenIds)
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
      let brokenIds = Set(core.map?.brokenMapIds ?? [])
      DispatchQueue.main.async {
        self?.mapsDidChange(hasMaps: hasMaps, countryIds: countryIds, versions: versions, brokenIds: brokenIds)
        completion()
      }
    }
  }

  /// Gives the core map, once it is loaded, to what only reads its maps, aside from the drawing.
  func withMap(_ action: @escaping (MWMWatchMap) -> Void) {
    let core = core
    queue.async {
      guard let map = core.map else { return }
      DispatchQueue.global(qos: .userInitiated).async { action(map) }
    }
  }

  private func mapsDidChange(hasMaps: Bool, countryIds: [String], versions: [String: Int64], brokenIds: Set<String>) {
    let hadMaps = self.hasMaps
    self.hasMaps = hasMaps
    if let map {
      onMapsChanged?(WatchMapCore(map: map, countryIds: countryIds, versions: versions, brokenIds: brokenIds))
    }
    if !hadMaps, hasMaps, myLocation == nil, let map {
      center = map.countryMapsCenter
    }
    requestRender()
  }

  // MARK: - Rendering

  /// While navigating and following the position, the map turns with the user, as the phone's and
  /// outdoor apps' navigation do, and the position sits low to show more of the way ahead; north up
  /// otherwise, unless the user asked for it.
  private var navigationView: (heading: Double, centerOffsetPx: CGPoint) {
    let followed = followedView
    guard let returning, let progress = returnProgress else { return followed }
    // Back to the position the map turns and moves its center to where the following shows them.
    let from = returning.from
    let offset = from.centerOffsetPx, target = followed.centerOffsetPx
    return (Self.turn(from.heading, toward: followed.heading, share: progress).0,
            CGPoint(x: offset.x + (target.x - offset.x) * progress, y: offset.y + (target.y - offset.y) * progress))
  }

  private var isPositionLow: Bool {
    MWMWatchMap.isPositionLow(isOuting: isOuting, isFollowing: isFollowing, isMapTurned: isMapTurned)
  }

  private var followedView: (heading: Double, centerOffsetPx: CGPoint) {
    guard isFollowing else { return leftView }
    // The core's place of the position: beside the panel, on an outing low while the map is turned.
    let isLow = isPositionLow
    let anchor = MWMWatchMap.followedAnchor(sizePx: sizePx, panelWidth: panelWidth, isLow: isLow,
                                            isOverCard: isPositionOverCard)
    // North up glides there as the turns along the way do: a tap on the compass turns the map, not jumps it.
    return (shownMapHeading, CGPoint(x: (anchor.x - 0.5) * sizePx.width, y: (anchor.y - 0.5) * sizePx.height))
  }

  /// The share of the screen's width a panel at its left edge takes: the followed position is in the middle of the
  /// rest, and what was in the middle of a map left there goes aside with a panel that comes. None yet.
  var panelWidth = 0.0 {
    willSet {
      if newValue != panelWidth {
        glideInPlace()
      }
    }
    didSet {
      if panelWidth != oldValue {
        if isPicking, offsetGlide == nil {
          centerInMiddle()
        }
        if !isFollowing, !isPicking, panelWidth > oldValue {
          makeWay(forPanel: panelWidth - oldValue)
        }
        updateOuting()
        cameraDidMove()
      }
    }
  }

  /// The card asks whether to skip a stop passed by.
  struct AskedStop: Equatable {
    let coordinate: CLLocationCoordinate2D
    /// The card's upper edge on the screen, in points.
    let cardTop: CGFloat

    static func == (lhs: AskedStop, rhs: AskedStop) -> Bool {
      lhs.coordinate.latitude == rhs.coordinate.latitude && lhs.coordinate.longitude == rhs.coordinate.longitude
        && lhs.cardTop == rhs.cardTop
    }
  }

  /// While it does the followed position is over the card, and the map is zoomed out once for the stop to be seen: both
  /// go back as they were with the answer.
  var askedStop: AskedStop? {
    willSet {
      if (newValue == nil) != (askedStop == nil) {
        glideInPlace()
      }
    }
    didSet {
      guard (askedStop == nil) != (oldValue == nil) else { return }
      if let askedStop {
        zoomOut(for: askedStop)
      } else if let before = zoomBeforeAsked {
        zoomBeforeAsked = nil
        // The user took the map meanwhile: left to them.
        if isFollowing, zoomedAt < askedAt {
          zoomByItself(to: before)
        }
      }
      cameraDidMove()
    }
  }

  /// A way back is built on the way: its card is where the position is.
  var isBuildingOnTheWay = false {
    willSet {
      if newValue != isBuildingOnTheWay {
        glideInPlace()
      }
    }
    didSet {
      if isBuildingOnTheWay != oldValue {
        cameraDidMove()
      }
    }
  }

  private var isPositionOverCard: Bool {
    askedStop != nil || isBuildingOnTheWay
  }

  private var zoomBeforeAsked: Double?
  private var askedAt: TimeInterval = 0

  private func zoomOut(for asked: AskedStop) {
    guard isFollowing, let map, let position = shownCoordinate, sizePx.width > 0 else { return }
    askedAt = ProcessInfo.processInfo.systemUptime
    let from = zoomEnd
    let target = map.askedZoom(from: from, position: position, stop: asked.coordinate, heading: followedView.heading,
                               sizePx: sizePx, panelWidth: panelWidth, cardTopPx: asked.cardTop * scale,
                               isBicycle: zoomsAsBicycle, tiltSetting: tiltSetting, secondsAfterZoom: askedAt - zoomedAt)
    if target != from {
      zoomBeforeAsked = from
      zoomByItself(to: target)
    }
  }

  private func zoomByItself(to target: Double) {
    if smoothsMovement {
      animateZoom(to: target)
    } else {
      zoom = target
    }
  }

  private func makeWay(forPanel share: Double) {
    // An area just shown is fitted anew beside the panel.
    guard let map, sizePx.width > 0, !mayFitAgain, slide == nil else { return }
    fitted = nil
    let center = CGPoint(x: sizePx.width * (1 - share) / 2, y: sizePx.height / 2)
    startSlide(to: coordinate(atPointPx: center, map: map, camera: camera))
  }

  /// The minimal panel over the map, in points; nil without it.
  var minimalPanelFrame: CGRect? {
    didSet {
      if minimalPanelFrame != oldValue {
        cameraDidMove()
      }
    }
  }

  /// Before the followed position's place on the screen changes, as an outing or its panel ends: it glides there.
  private func glideInPlace() {
    guard isFollowing, fliesCamera, sizePx.width > 0 else { return }
    returning = Returning(from: camera, start: ProcessInfo.processInfo.systemUptime,
                          seconds: Constants.returnMinSeconds)
    startAnimating()
  }

  /// The heading of the map while navigating or along the compass; changes of a few degrees are not drawn.
  @Published private var mapHeading = 0.0
  /// The arrow on the route's line while navigating, from the last position the guidance matched.
  private var routeSnap: Navigator.RouteSnap? {
    didSet { user.coordinate = shownCoordinate }
  }

  func setRouteSnap(_ snap: Navigator.RouteSnap?) {
    routeSnap = snap
    updateMapHeading()
    moveShown()
  }

  /// The guidance waits, another route is built, and the user goes on: the arrow stays on the line of the route
  /// where it was matched last only until the way turns.
  private func dropTurnedSnap() {
    guard let snap = routeSnap, snap.isHeld, !positionHeading.isStillAlong(snap.course) else { return }
    setRouteSnap(nil)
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

  /// What is drawn: the position, the map's heading and the position's mark on their way to the latest ones.
  private var shownPosition: CLLocationCoordinate2D?
  private var shownMapHeading = 0.0
  /// The degrees the map is leaned back by, on their way to the core's.
  private var shownTilt = 0.0
  /// The dot or the arrow and where it points, by the core as on Wear OS.
  private let positionMarker = WatchPositionMarker()
  /// The glides and the return to the position, at the screen's rate while any goes on.
  private var animation: Task<Void, Never>?
  /// The time of its last step.
  private var steppedAt: TimeInterval = 0
  /// While nothing it moves would be seen, on the way to this aim.
  private var glidePause: (end: Task<Void, Never>, aim: WatchGlideAim)?
  /// On the screen now.
  private var drawnPicture: WatchGlidePicture?

  /// Back to the position: the camera goes from where the map was over the seconds.
  private struct Returning {
    let from: MapCamera
    let start: TimeInterval
    let seconds: TimeInterval
  }

  private var returning: Returning?

  /// The eased share of the way back to the position, nil when not going back.
  private var returnProgress: Double? {
    guard let returning else { return nil }
    let time = min((ProcessInfo.processInfo.systemUptime - returning.start) / returning.seconds, 1)
    // Ease out, as the zoom and the panning.
    return 1 - pow(1 - time, 3)
  }

  /// The center while following the drawn position: on the way to it when going back.
  private func followedCenter(of position: CLLocationCoordinate2D) -> CLLocationCoordinate2D {
    guard let returning, let progress = returnProgress else { return position }
    let from = returning.from.center
    return CLLocationCoordinate2D(latitude: from.latitude + (position.latitude - from.latitude) * progress,
                                  longitude: from.longitude + (position.longitude - from.longitude) * progress)
  }

  /// Only a bright screen glides; Always On and the background draw the latest at once.
  private var smoothsMovement: Bool {
    powerState.isVisible && !powerState.isAlwaysOn
  }

  /// With Reduce Motion the map is at once where the app or a button sends it. The position and the turns along the way
  /// glide on: what moves is the user, and by jumps they would be harder to follow. As Flights on Wear OS.
  private var fliesCamera: Bool {
    smoothsMovement && !WKAccessibilityIsReduceMotionEnabled()
  }

  /// Of a flight begun now; or long ago, for its first step to be its last.
  private var flightStart: Date {
    WKAccessibilityIsReduceMotionEnabled() ? .distantPast : .now
  }

  /// The drawn position, heading and mark go to the latest ones: at once, or gliding on a bright screen. Behind a dialog
  /// at once too, but a way back to the position begun by its answer waits for the map.
  private func moveShown() {
    updateOuting()
    let target = shownCoordinate
    let jumps = target.flatMap { target in
      shownPosition.map { CLLocation(latitude: $0.latitude, longitude: $0.longitude)
        .distance(from: CLLocation(latitude: target.latitude, longitude: target.longitude))
      }
    }.map { $0 > Constants.smoothingMaxJumpMeters } ?? true
    let isUnseen = powerPlan.mapRests && returning == nil
    guard smoothsMovement, !jumps, !isUnseen else {
      animation?.cancel()
      animation = nil
      returning = nil
      shownPosition = target
      shownMapHeading = mapHeading
      shownTilt = tilt
      if isFollowing, let target {
        center = target
      }
      requestRender()
      return
    }
    startAnimating()
  }

  /// Behind a dialog all wait for the map (restChanged).
  private func startAnimating() {
    guard !powerPlan.mapRests else { return }
    guard animation == nil else {
      // Something else to glide to, asked by hand too: from now on.
      if let glidePause {
        glidePause.end.cancel()
        steppedAt = ProcessInfo.processInfo.systemUptime
      }
      return
    }
    steppedAt = ProcessInfo.processInfo.systemUptime
    glidePause = nil
    animation = Task { @MainActor [weak self] in
      while !Task.isCancelled {
        if let pause = self?.glidePause {
          await pause.end.value
        } else {
          try? await Task.sleep(for: .seconds(Constants.animationStep))
        }
        guard let self, !Task.isCancelled else { return }
        let now = ProcessInfo.processInfo.systemUptime
        if let pause = glidePause {
          glidePause = nil
          passPause(until: now - Constants.animationStep, aim: pause.aim)
        }
        let glided = stepShown(seconds: now - steppedAt)
        steppedAt = now
        let isReturning = returning != nil
        let returned = (returnProgress ?? 1) >= 1
        if isFollowing, let shownPosition {
          center = followedCenter(of: shownPosition)
        }
        if returned {
          returning = nil
        }
        let isLast = glided && returned
        // The way back is of the user's hand: at the full rate, as a drag.
        if isLast || isReturning || isGlideSeen {
          cameraDidMove()
        } else {
          updateNorth()
        }
        if isLast {
          break
        }
        pauseGlide()
      }
      guard let self, !Task.isCancelled else { return }
      animation = nil
      // At rest the frame is composed for the camera: turned or scaled it is blurred, and its labels tilt.
      if layer.placement.rotation != 0 || layer.placement.scale != 1 || layer.frame?.tilt != shownTilt {
        requestRender()
      }
    }
  }

  /// A dialog came over the map: what glides stops where it is. It is gone: the glides go on.
  private func restChanged() {
    if powerPlan.mapRests {
      animation?.cancel()
      animation = nil
    } else {
      startAnimating()
      moveShown()
    }
  }

  /// What the glides have come to.
  private var glidePicture: WatchGlidePicture {
    let camera = camera
    let position = myLocation == nil ? resumedAt : shownPosition ?? shownCoordinate
    return WatchGlidePicture(center: camera.center, zoom: camera.zoom, heading: camera.heading,
                             centerOffsetPx: camera.centerOffsetPx, tilt: camera.tilt,
                             position: position ?? kCLLocationCoordinate2DInvalid,
                             latestPosition: shownCoordinate ?? position ?? kCLLocationCoordinate2DInvalid,
                             mark: positionMarker.mark(in: view), isDimmed: ObjCBool(myLocation == nil || isPositionLost))
  }

  /// Something has moved by what can be seen since the last picture drawn: a step of a trembling wrist mostly moves the
  /// arrow by a small part of a pixel.
  private var isGlideSeen: Bool {
    guard let map, let drawnPicture else { return true }
    return WatchPositionMarker.isShiftSeen(from: drawnPicture, to: glidePicture, screen: glideScreen(map))
  }

  private func glideScreen(_ map: MWMWatchMap) -> WatchGlideScreen {
    WatchGlideScreen(size: sizePx, pxPerPoint: scale, tileSize: map.tileSizePx)
  }

  /// What the glides go by until any news.
  private var glideAim: WatchGlideAim {
    WatchGlideAim(isOuting: ObjCBool(isOuting), isHeadingUp: ObjCBool(turnsWithUser),
                  isFollowing: ObjCBool(isFollowing), isMapTurned: ObjCBool(isMapTurned), mapHeading: mapHeading,
                  routeCourse: routeCourse, view: view)
  }

  /// No steps until the next one that shows something (wearable::GetGlidePause): most of what a glide costs is waking.
  /// Not while something else moves the map.
  private func pauseGlide() {
    guard let map, let drawnPicture, returning == nil, !isDragging, zoomAnimation == nil, offsetGlide == nil,
          slide == nil, shownTilt == tilt else { return }
    let aim = glideAim
    let seconds = positionMarker.pause(after: glidePicture, drawn: drawnPicture, heading: positionHeading, aim: aim,
                                       screen: glideScreen(map))
    guard seconds > 0 else { return }
    glidePause = (Task { try? await Task.sleep(for: .seconds(seconds + Constants.animationStep)) }, aim)
  }

  /// The glides at the time, as with a step at each frame of the pause: none of them would have been seen.
  private func passPause(until time: TimeInterval, aim: WatchGlideAim) {
    guard time > steppedAt else { return }
    _ = glidePosition(seconds: time - steppedAt)
    _ = glideHeading(seconds: time - steppedAt)
    positionMarker.step(from: steppedAt, to: time, heading: positionHeading, aim: aim)
    steppedAt = time
  }

  /// Before the compass or the GPS tells something new, or anything is drawn: the glide goes on from here at once.
  private func endPause() {
    guard animation != nil, let pause = glidePause else { return }
    passPause(until: ProcessInfo.processInfo.systemUptime, aim: pause.aim)
    pause.end.cancel()
  }

  /// One step of the glide; true once the drawn values are at the latest ones.
  private func stepShown(seconds: TimeInterval) -> Bool {
    var done = glidePosition(seconds: seconds)
    // The core's look and course glide between the compass's and the GPS's steps themselves: the map's turn follows
    // them by its steps of 5°.
    updateMapHeading()
    let headingDone = glideHeading(seconds: seconds)
    let tilt = tilt
    shownTilt = fliesCamera ? MWMWatchMap.stepTilt(from: shownTilt, to: tilt, seconds: seconds) : tilt
    done = done && shownTilt == tilt
    aimMark()
    positionMarker.step(seconds: seconds)
    return done && headingDone && positionMarker.isSettled && positionHeading.isSettled
  }

  private func glidePosition(seconds: TimeInterval) -> Bool {
    guard let target = shownCoordinate, let current = shownPosition else {
      shownPosition = shownCoordinate
      return true
    }
    let share = 1 - exp(-seconds / Constants.positionSmoothingSeconds)
    let next = CLLocationCoordinate2D(latitude: current.latitude + (target.latitude - current.latitude) * share,
                                      longitude: current.longitude + (target.longitude - current.longitude) * share)
    let left = CLLocation(latitude: next.latitude, longitude: next.longitude)
      .distance(from: CLLocation(latitude: target.latitude, longitude: target.longitude))
    shownPosition = left < 0.3 ? target : next
    return left < 0.3
  }

  private func glideHeading(seconds: TimeInterval) -> Bool {
    let share = 1 - exp(-seconds / Constants.turnSmoothingSeconds)
    let (heading, isThere) = Self.turn(shownMapHeading, toward: mapHeading, share: share)
    shownMapHeading = heading
    return isThere
  }

  /// An outing began or ended: one begins without the direction of the last (wearable::PositionHeading::SetOuting).
  private func updateDirection() {
    positionHeading.setOuting(isOuting)
    dropHeadingUp()
    aimMark()
  }

  private func aimMark() {
    positionMarker.aim(isOuting: isOuting, wayCourse: bearing, look: heading ?? -1, lastWay: positionHeading.lastWay,
                       isMapTurned: isFollowing && isMapTurned)
  }

  /// The mark glides to the latest one, or is it at once.
  private func updateMark() {
    aimMark()
    guard !positionMarker.isSettled else { return }
    if smoothsMovement {
      startAnimating()
    } else {
      positionMarker.step(seconds: .infinity)
    }
  }

  /// An angle turned by a share of the shortest way toward another; whether it is there.
  private static func turn(_ angle: Double, toward target: Double, share: Double) -> (Double, Bool) {
    let difference = (target - angle + 540).truncatingRemainder(dividingBy: 360) - 180
    guard abs(difference) > 0.5 else { return (target, true) }
    return ((angle + difference * share + 360).truncatingRemainder(dividingBy: 360), false)
  }

  /// North up or with the user, a navigation unless asked otherwise, else as asked.
  private var turnsWithUser: Bool {
    isNavigating ? !isNorthUpNavigating : isHeadingUp
  }

  private func updateMapHeading(force: Bool = false) {
    // On an outing the way the user goes, held while standing, without one along the compass (wearable::GetMapTurn,
    // wearable::TurnMap).
    let target = WatchHeading.turnMap(isOuting: isOuting, isHeadingUp: turnsWithUser, current: mapHeading,
                                      wayCourse: bearing, look: heading ?? -1, force: force)
    // Set once: each set would redraw the views watching it.
    if target != mapHeading {
      mapHeading = target
    }
    let isTurned = WatchHeading.isMapTurned(isOuting: isOuting, isHeadingUp: turnsWithUser, wasTurned: isMapTurned,
                                            wayCourse: bearing, look: heading ?? -1)
    if isTurned != isMapTurned {
      if isOuting {
        // The position goes low with the turn, or back to the middle.
        glideInPlace()
      }
      isMapTurned = isTurned
      updateOuting()
    }
  }

  /// The position's mark at the point of the screen, in pixels, on the map turned by the camera.
  private func markPosition(_ mark: WatchPositionMark, at point: CGPoint, map camera: MapCamera, scale: CGFloat,
                            accuracyRadius: CGFloat, isDimmed: Bool) -> MapLayer.Position {
    MapLayer.Position(point: CGPoint(x: point.x / scale, y: point.y / scale), dotRadius: mark.dotRadius,
                      arrowSize: mark.arrowSize, arrowOffset: mark.arrowOffset, edge: mark.edge,
                      angle: mark.angle - camera.heading, accuracyRadius: accuracyRadius,
                      isDimmed: isDimmed)
  }

  /// Where the user goes: the last trusted course, held while standing; on the route, along it, as the phone's arrow.
  /// Negative before the first course.
  private var bearing: Double {
    positionHeading.wayCourse(routeCourse: routeCourse)
  }

  private var routeCourse: Double {
    routeSnap.map { $0.isHeld ? -1 : $0.course } ?? -1
  }

  /// The recovered workout ended before a fix: its last position is no longer the user's.
  func forgetResumed() {
    guard resumedAt != nil else { return }
    resumedAt = nil
    moveShown()
  }

  /// The running workout's moving and lost, nil once it ends; its way of travel for the tracker too.
  func setWorkoutMark(_ mark: WorkoutMark?) {
    workoutMark = mark
    // The workout ended before a fix: its last journaled position is no longer the user's.
    if mark == nil {
      resumedAt = nil
    }
    if let mark {
      zoomsAsBicycle = mark.isBicycle
      positionTracker.setBicycle(mark.isBicycle)
    }
    updateTracker()
    moveShown()
  }

  /// The way of travel of the route followed before its workout begins (the approach to its start).
  func setBicycle(_ isBicycle: Bool) {
    guard workoutMark == nil else { return }
    zoomsAsBicycle = isBicycle
    positionTracker.setBicycle(isBicycle)
    updateTracker()
  }

  /// Moving and lost now, and checked again when they change without a position.
  private func updateTracker() {
    positionTracker.tick()
    let wasLost = isPositionLost
    isMoving = workoutMark?.isMoving ?? positionTracker.isMoving
    isPositionLost = workoutMark?.isLost ?? positionTracker.isLost
    if isPositionLost != wasLost {
      moveShown()
    }
    trackerCheck?.cancel()
    guard let next = positionTracker.nextChange else { return }
    trackerCheck = Task { @MainActor [weak self] in
      try? await Task.sleep(for: .seconds(max(next.timeIntervalSinceNow, 0) + 0.05))
      guard let self, !Task.isCancelled else { return }
      updateTracker()
      moveShown()
    }
  }

  /// The speed for the auto zoom: the watch's, or from the last positions when it gives none.
  private var speed: Double {
    positionHeading.speed
  }

  // MARK: Frames

  /// How the map is shown now.
  private var camera: MapCamera {
    let view = navigationView
    return MapCamera(center: center, zoom: zoom, heading: view.heading, centerOffsetPx: view.centerOffsetPx,
                     tilt: shownTilt)
  }

  /// What the next frame is composed for: the camera now, but what a glide shows next (wearable::screen::GetFrameZoom).
  private var frameCamera: MapCamera {
    var camera = camera
    camera.zoom = MWMWatchMap.frameZoom(from: zoom, to: zoomEnd, last: layer.frame.map { $0.camera.zoom as NSNumber })
    if camera.zoom < zoom {
      camera.tilt = tilt
    } else if animation != nil {
      // Leaned back it sees farther.
      camera.tilt = max(camera.tilt, tilt)
    }
    return camera
  }

  /// The view the map goes to: the tiles are rendered for it.
  private var cameraEnd: MapCamera {
    var camera = camera
    camera.zoom = zoomEnd
    camera.tilt = tilt
    if zoomAnimation != nil, let zoomCenter, !isDragging, !isFollowing {
      camera.center = zoomCenter
    }
    return camera
  }

  /// The angle the map goes to: on an outing always, by the zoom (wearable::GetTiltDegrees).
  private var tilt: Double {
    MWMWatchMap.tilt(isOuting: isOuting, isBicycle: zoomsAsBicycle, zoom: zoomEnd, setting: tiltSetting)
  }

  /// For trials, in debug builds only: the tilt's degrees, 0 for none, negative for the core's own.
  @Published var tiltSetting = UserDefaults.standard.object(forKey: Constants.tiltKey) as? Double ?? -1 {
    didSet {
      UserDefaults.standard.set(tiltSetting, forKey: Constants.tiltKey)
      updateTilt()
    }
  }

  /// Something the tilt depends on changed: it goes there, or is there at once off a bright screen.
  private func updateTilt() {
    guard shownTilt != tilt else { return }
    if fliesCamera {
      startAnimating()
    } else {
      shownTilt = tilt
    }
  }

  /// The camera moved: the last frame follows it, a new one is composed when it no longer fills the screen.
  private func cameraDidMove() {
    updateLayer()
    guard !frameCoversScreen else { return }
    if isRendering {
      map?.interruptTiles()
    } else {
      requestRender()
    }
  }

  /// The last frame, moved to the camera now, still fills the screen with half of its margin to spare.
  private var frameCoversScreen: Bool {
    guard let map, let frame = layer.frame, frame.screenPx == sizePx else { return false }
    // Zooming composes new frames, as when dragging: the scaled frame loses its sharpness.
    guard frameCamera.zoom == frame.camera.zoom else { return false }
    return fills(frame, map: map, camera: camera, sparePx: Constants.frameMarginPoints * scale / 2)
  }

  /// Whether the frame has tiles in all the screen where the camera shows it, this far from their edge.
  private func fills(_ frame: MapLayer.Frame, map: MWMWatchMap, camera: MapCamera, sparePx: Double) -> Bool {
    let corners = [CGPoint.zero, CGPoint(x: sizePx.width, y: 0), CGPoint(x: 0, y: sizePx.height),
                   CGPoint(x: sizePx.width, y: sizePx.height)]
    let points = corners.flatMap { corner in
      let coordinate = coordinate(atPointPx: corner, map: map, camera: camera)
      let point = framePointPx(of: coordinate, map: map, frame: frame)
      return [NSNumber(value: point.x), NSNumber(value: point.y)]
    }
    return MWMWatchMap.isSeen(points, sizePx: frame.screenPx, centerOffsetPx: frame.centerOffsetPx, tilt: frame.tilt,
                              marginPx: Constants.frameMarginPoints * scale, sparePx: sparePx)
  }

  /// The frame's pixels to the screen's: moved, turned and scaled on the ground around the center's point, which the
  /// tilt then leans back.
  private func projection(of frame: MapLayer.Frame, map: MWMWatchMap, camera: MapCamera,
                          rotation: Double) -> simd_double3x3 {
    var flat = camera
    flat.tilt = 0
    let anchor = SIMD2(sizePx.width / 2 + camera.centerOffsetPx.x, sizePx.height / 2 + camera.centerOffsetPx.y)
    let center = screenPointPx(of: frame.camera.center, map: map, camera: flat)
    let offset = frame.camera.centerOffsetPx
    let ground = CGAffineTransform(translationX: center.x - anchor.x, y: center.y - anchor.y)
      .rotated(by: rotation * .pi / 180)
      .scaledBy(x: pow(2, camera.zoom - frame.camera.zoom), y: pow(2, camera.zoom - frame.camera.zoom))
      .translatedBy(x: -frame.sizePx.width / 2 - offset.x, y: -frame.sizePx.height / 2 - offset.y)
    let tilt = MWMWatchMap.tiltMatrix(camera.tilt, screenHeightPx: sizePx.height)
    return simd_double3x3(CGAffineTransform(translationX: anchor.x, y: anchor.y)) * tilt * simd_double3x3(ground)
  }

  /// The last frame placed for the camera now, the position over it and the north.
  private func updateLayer() {
    guard let map, sizePx.width > 0 else { return }
    // Something else is drawn, a new frame of the map: with what the glide has come to.
    endPause()
    updateTilt()
    updateMark()
    let camera = camera
    if let frame = layer.frame {
      let shown = frame.camera
      // The frame is centered on the screen; its center's point goes where the camera shows it now.
      let point = screenPointPx(of: shown.center, map: map, camera: camera)
      var placement = MapLayer.Placement(
        offset: CGSize(width: (point.x - sizePx.width / 2 - shown.centerOffsetPx.x) / scale,
                       height: (point.y - sizePx.height / 2 - shown.centerOffsetPx.y) / scale),
        rotation: (shown.heading - camera.heading + 540).truncatingRemainder(dividingBy: 360) - 180,
        scale: pow(2, camera.zoom - shown.zoom),
        anchor: UnitPoint(x: 0.5 + shown.centerOffsetPx.x / frame.sizePx.width,
                          y: 0.5 + shown.centerOffsetPx.y / frame.sizePx.height)
      )
      if placement.rotation == 0, placement.scale == 1 {
        // Moved by whole pixels the frame stays sharp.
        placement.offset = CGSize(width: (placement.offset.width * scale).rounded() / scale,
                                  height: (placement.offset.height * scale).rounded() / scale)
      }
      if camera.tilt > 0 {
        placement.projection = projection(of: frame, map: map, camera: camera, rotation: placement.rotation)
      }
      if placement != layer.placement {
        layer.placement = placement
      }
    }
    var position: MapLayer.Position?
    let mark = positionMarker.mark(in: view)
    if myLocation != nil, let shown = shownPosition ?? shownCoordinate {
      let point = screenPointPx(of: shown, map: map, camera: camera)
      let metersPerDegree = 111_320.0
      let east = CLLocationCoordinate2D(
        latitude: shown.latitude,
        longitude: shown.longitude + mark.accuracyMeters /
          (metersPerDegree * max(cos(shown.latitude * .pi / 180), 0.01))
      )
      // On the flat map: leaned back, the circle would change its size as the map turns.
      var flat = camera
      flat.tilt = 0
      let edge = screenPointPx(of: east, map: map, camera: flat)
      let middle = screenPointPx(of: shown, map: map, camera: flat)
      let radius = WatchPositionMarker.accuracyRadius(hypot(edge.x - middle.x, edge.y - middle.y), screen: sizePx) / scale
      position = markPosition(mark, at: point, map: camera, scale: scale, accuracyRadius: radius,
                              isDimmed: isPositionLost)
    } else if myLocation == nil, let resumedAt {
      // Before the first fix of a recovered workout, its last journaled position, dimmed, as on Wear OS (S11).
      position = markPosition(mark, at: screenPointPx(of: resumedAt, map: map, camera: camera), map: camera,
                              scale: scale, accuracyRadius: 0, isDimmed: true)
    }
    if position != layer.position {
      layer.position = position
    }
    direction.update(shown: position == nil ? nil : shownPosition ?? shownCoordinate, position: shownCoordinate, map: map,
                     camera: camera, sizePx: sizePx, panelWidth: panelWidth, controls: directionControlsPx,
                     wayName: ownWayNameFrame(), scale: scale)
    placeWayName()
    if isFollowing {
      let offset = followedView.centerOffsetPx
      ownPlacePx = panelWidth > 0 ? CGPoint(x: sizePx.width / 2 + offset.x, y: sizePx.height / 2 + offset.y)
        : Constants.noPlacePx
    }
    updateScaleRing(camera, map: map)
    updateNorth()
    drawnPicture = glidePicture
  }

  /// The arrows of the guidance and the compass button have their own steps: with the map and the arrow at rest too.
  private func updateNorth() {
    let north = -(heading ?? camera.heading)
    self.north.update(north)
    let face = isFollowing && isMapTurned ? CompassFace(north: north, shown: compassFace) : nil
    if face != compassFace {
      compassFace = face
    }
  }

  private func requestRender() {
    updateLayer()
    guard let map, sizePx.width > 0, powerPlan.drawsMap else { return }
    if isRendering {
      needsRender = true
      map.interruptTiles()
      return
    }
    let now = ProcessInfo.processInfo.systemUptime
    // While dragging, gliding or zooming the last frame follows the finger, the position or the crown (MapLayer):
    // fewer frames are composed, unless there is something to see around it.
    let isMoving = (isDragging || animation != nil || now - lastZoomChange < Constants.dragFrameInterval * 2)
      && layer.frame.map { fills($0, map: map, camera: camera, sparePx: 0) } == true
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
      renderTiles()
      return
    }
    lastFrameTime = now
    isRendering = true
    let camera = frameCamera, sizePx = sizePx, core = core
    let marginPx = Constants.frameMarginPoints * scale
    let shape = MWMWatchMap.frameShape(sizePx: sizePx, centerOffsetPx: camera.centerOffsetPx, tilt: camera.tilt,
                                       marginPx: marginPx)
    queue.async { [weak self] in
      guard let map = core.map else { return }
      map.setHeading(camera.heading, centerOffsetPx: camera.centerOffsetPx, tilt: camera.tilt)
      let frame = map.newFrame(withCenter: camera.center, zoom: camera.zoom, sizePx: sizePx, marginPx: marginPx)
      let labels = map.labels
      let hasMovedLabels = map.hasMovedLabels
      let background = map.backgroundArgb
      DispatchQueue.main.async {
        guard let self else { return }
        if let frame, let labels {
          // Placed for the camera now: the map moved on while it was composed.
          var ground = camera
          ground.centerOffsetPx = shape.centerOffsetPx
          ground.tilt = 0
          self.layer.frame = MapLayer.Frame(image: frame, labels: labels, camera: ground, sizePx: shape.sizePx,
                                            screenPx: sizePx, centerOffsetPx: camera.centerOffsetPx,
                                            tilt: camera.tilt, background: Color(argb: background))
          self.updateLayer()
          // It may show what was not placed before.
          self.refreshPicked()
        }
        self.isRendering = false
        if self.needsRender || !self.frameCoversScreen {
          self.needsRender = false
          self.requestRender()
        } else {
          if hasMovedLabels {
            self.placeLabelsLater()
          }
          self.renderTiles()
        }
      }
    }
  }

  /// The map of an outing tells only what a hiker reads, and the name of the way being followed: a frame is drawn when
  /// that changes.
  private func updateOuting() {
    let core = core, isOuting = isOuting
    let position = shownCoordinate ?? resumedAt ?? kCLLocationCoordinate2DInvalid
    let sizePx = sizePx, freeWidthPx = sizePx.width * (1 - panelWidth)
    queue.async { [weak self] in
      guard core.map?.setOuting(isOuting, position: position, freeWidthPx: freeWidthPx,
                                screenPx: sizePx) == true else { return }
      DispatchQueue.main.async { self?.requestRender() }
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

  private let tilePacer = WatchTilePacer()
  private var delayedTiles: Task<Void, Never>?
  /// No tiles ahead of the ones needed, as fewer frames.
  private var savesTiles: Bool { powerPlan.minFrameIntervalSeconds > 0 }

  /// The tiles still missing where the map goes, if it is time for them; then a frame with them.
  private func renderTiles() {
    guard !isRendering, sizePx.width > 0, powerPlan.drawsMap else { return }
    isRendering = true
    let camera = cameraEnd, sizePx = sizePx, core = core
    let step = tilePacer.step(at: ProcessInfo.processInfo.systemUptime, saving: savesTiles)
    let marginPx = Constants.frameMarginPoints * scale
    map?.allowTiles()
    queue.async { [weak self] in
      guard let map = core.map else { return }
      map.setHeading(camera.heading, centerOffsetPx: camera.centerOffsetPx, tilt: camera.tilt)
      // A frame after each batch of tiles, not after each tile: a frame costs as much as a simple tile.
      let hasRendered = map.renderTiles(withCenter: camera.center, zoom: camera.zoom, sizePx: sizePx,
                                        marginPx: marginPx, step: step, seconds: Constants.tilesBatchSeconds)
      DispatchQueue.main.async {
        guard let self else { return }
        self.isRendering = false
        // With nothing new and a frame already set for later, asking for one would only come back here at once.
        if hasRendered || self.needsRender || (self.delayedRender == nil && !self.frameCoversScreen) {
          self.needsRender = false
          self.requestRender()
        } else {
          self.onDrawn?()
          self.onDrawn = nil
          self.renderTilesLater()
        }
      }
    }
  }

  /// The next ones when it is time for them.
  private func renderTilesLater() {
    delayedTiles?.cancel()
    let wait = tilePacer.secondsToNext(at: ProcessInfo.processInfo.systemUptime, saving: savesTiles)
    guard wait > 0 else { return }
    delayedTiles = Task { @MainActor [weak self] in
      try? await Task.sleep(for: .seconds(wait))
      guard !Task.isCancelled else { return }
      self?.renderTiles()
    }
  }

  /// One position, or several that waited together (PWR-19), by their times.
  private func didUpdate(_ locations: [CLLocation]) {
    guard let location = locations.last else { return }
    if isMotionRunning {
      power.position(latitude: location.coordinate.latitude, longitude: location.coordinate.longitude,
                     accuracy: location.horizontalAccuracy, time: ProcessInfo.processInfo.systemUptime)
      if powerState.isStationary {
        // Coarse positions on a rest only tell when the user leaves: they would move the arrow and the
        // guidance off the way. So all of a batch, also of the one that ends the rest: a single one is not recorded
        // there either.
        checkRest()
        return
      }
    }
    endPause()
    let isFirst = myLocation == nil
    myLocation = location
    positionMarker.setAccuracy(of: location)
    positionTracker.add(location)
    updateTracker()
    // After the moving it is trusted by.
    positionHeading.add(location)
    updateMapHeading()
    onLocation?(location, locations.dropLast())
    dropTurnedSnap()
    if isFarFromViewPlace(location.coordinate) {
      applyStyle()
    }
    // The first position on a fresh install follows, unless an overview waits for its fit (review 7).
    if isFollowing || (isFirst && !hasSavedCenter && fitted == nil && !isPicking) {
      isFollowing = true
      let sinceZoom = ProcessInfo.processInfo.systemUptime - zoomedAt
      // Not while a card shows where a stop is, or that a way back is built.
      if isOuting, autoZoom, !isPositionOverCard {
        let from = zoomEnd
        let target = MWMWatchMap.autoZoom(from: from, isBicycle: zoomsAsBicycle, speed: speed,
                                          secondsAfterZoom: sinceZoom)
        if target != from {
          zoomByItself(to: target)
        }
      }
    }
    moveShown()
    // How far what is under the mark is.
    refreshPicked()
  }

  /// The mark stays where the filter's last position is: standing, the fixes around it would move it to and fro.
  private func didUpdateAccuracy(_ location: CLLocation) {
    if myLocation != nil, positionMarker.setAccuracy(of: location) {
      updateLayer()
    }
  }

  /// Set once: each set would redraw the views watching it.
  fileprivate func updateLocating() {
    let isLocating = myLocation == nil && Self.isAllowed(locationManager.authorizationStatus)
    if isLocating != self.isLocating {
      self.isLocating = isLocating
    }
  }
}

// MARK: - Power

/// The sensors and the frames follow what the user sees and does (WatchPower): no positions with the wrist
/// down unless guiding or recording, no compass off the map, no map in Always On (the next turn and the
/// metrics instead), the precise positions paused on a rest.
extension MapModel {
  /// The screen is bright, dimmed with the wrist down (Always On), or the app is in the background.
  func setScreen(isVisible: Bool, isAlwaysOn: Bool) {
    guard powerState.isVisible != isVisible || powerState.isAlwaysOn != isAlwaysOn else { return }
    if isVisible {
      // The sun rose or set while the app slept.
      applyStyle()
    } else if let place = myLocation?.coordinate {
      UserDefaults.standard.set([place.latitude, place.longitude], forKey: Constants.placeKey)
    }
    powerState.isVisible = isVisible
    powerState.isAlwaysOn = isAlwaysOn
    if !isVisible {
      cancelPicking()
    }
    // A check missed while the app slept is made now.
    updateTracker()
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

  /// A dialog over the whole of the screen (CoversMap) is shown or gone: the map rests behind it.
  func setCover(_ id: UUID, isShown: Bool) {
    if isShown {
      covers.insert(id)
    } else {
      covers.remove(id)
    }
    guard powerState.isMapCovered == covers.isEmpty else { return }
    powerState.isMapCovered = !covers.isEmpty
    updatePower()
  }

  /// A navigation or a track recording runs: it needs every position, also with the screen off.
  func setActive(_ isActive: Bool) {
    guard powerState.isActive != isActive else { return }
    glideInPlace()
    powerState.isActive = isActive
    updateDirection()
    updateMapHeading()
    updatePower()
    moveShown()
  }

  private func updatePower() {
    powerState.isLowPower = ProcessInfo.processInfo.isLowPowerModeEnabled
    powerState.thermal = WatchThermal(rawValue: ProcessInfo.processInfo.thermalState.rawValue) ?? .nominal
    updateMotion()
    powerState.isStationary = isMotionRunning && power.isStationary
    let old = powerPlan
    let plan = WatchPower.plan(for: powerState)
    powerPlan = plan
    if !plan.drawsMap {
      scaleRing.hide()
    }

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
      locationManager.distanceFilter = plan.distanceFilterMeters > 0 && !isPositionAwaited
        ? plan.distanceFilterMeters : kCLDistanceFilterNone
      if !isLocationRunning {
        locationManager.startUpdatingLocation()
        isLocationRunning = true
      }
    }

    accuracyFollower.setRunning(plan.followsAccuracy, accuracy: locationManager.desiredAccuracy)

    positionHeading.setCompassFilter(plan.headingFilterDegrees)
    positionHeading.setDistanceFilter(isGpsResting ? 0 : plan.distanceFilterMeters)
    if plan.compass, usesCompass, CLLocationManager.headingAvailable() {
      locationManager.headingFilter = plan.headingFilterDegrees
      if !isHeadingRunning {
        locationManager.startUpdatingHeading()
        isHeadingRunning = true
        isLookKept = false
      }
    } else if isHeadingRunning || isLookKept {
      if isHeadingRunning {
        locationManager.stopUpdatingHeading()
        isHeadingRunning = false
      }
      isLookKept = plan.mapRests
      if !isLookKept {
        // An old look would point wrong.
        positionHeading.stopCompass()
        moveShown()
      }
    }
    if plan.mapRests != old.mapRests {
      restChanged()
    }

    if plan.drawsMap, !old.drawsMap || plan.compass != old.compass {
      requestRender()
    }
    if plan.location != old.location || plan.distanceFilterMeters != old.distanceFilterMeters {
      positionTracker.setPlan(distanceFilter: plan.distanceFilterMeters, resting: isGpsResting)
      updateTracker()
      onPowerPlan?()
    }
  }

  /// The motion coprocessor tells a rest cheaply; only while guiding or recording.
  func updateMotion() {
    // With the maximum accuracy the positions do not pause on a rest: no need to tell it.
    let status = CMMotionActivityManager.authorizationStatus()
    let wants = powerState.isActive && powerState.gpsMode != .maximum && CMMotionActivityManager.isActivityAvailable()
      && ![.denied, .restricted].contains(status) && !isMotionDeclined
    if wants, !isMotionRunning, status == .notDetermined, !hasAnsweredMotion {
      // The system asks after the app's note.
      isAskingMotion = true
      return
    }
    if wants, !isMotionRunning {
      isMotionRunning = true
      motion.startActivityUpdates(to: .main) { [weak self] activity in
        guard let self, let activity, activity.confidence != .low else { return }
        let isMoving = activity.walking || activity.running || activity.cycling || activity.automotive
        // An unknown activity tells neither (review 6): not moving for a stop or a loss of the GPS, as with no
        // motion; the power plan keeps the precise GPS for it.
        let isStill: Bool? = isMoving ? false : activity.stationary ? true : nil
        power.motion(isStill: isStill == true, time: ProcessInfo.processInfo.systemUptime)
        positionTracker.setMotion(still: isStill.map { NSNumber(value: $0) })
        updateTracker()
        onMotion?(isStill)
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
      // Not known any more: a stale "moving" would make the next silent stop a loss (review 2 R3-6).
      positionTracker.setMotion(still: nil)
      updateTracker()
      onMotion?(nil)
    }
  }

  private func checkRest() {
    if power.isStationary != powerState.isStationary {
      logger.info("Rest: \(self.power.isStationary)")
      updatePower()
    }
  }
}

// MARK: - Access notes

extension MapModel {
  fileprivate static func isDenied(_ status: CLAuthorizationStatus) -> Bool {
    status == .denied || status == .restricted
  }

  fileprivate static func isAllowed(_ status: CLAuthorizationStatus) -> Bool {
    status == .authorizedAlways || status == .authorizedWhenInUse
  }

  /// Asked away from the main thread, which it may hold up.
  private nonisolated static func areLocationServicesOn() async -> Bool {
    CLLocationManager.locationServicesEnabled()
  }

  /// Whether the positions may come. Without the access the note tells why and asks for it, `retry` running once it is
  /// given, as on Wear OS; refused before, the note names the settings: watchOS lets no app open them, so what was
  /// asked for is the user's to do again.
  func canLocate(retry: @escaping () -> Void) -> Bool {
    let status = locationManager.authorizationStatus
    if status == .notDetermined {
      afterLocation = retry
      isAskingLocation = true
      return false
    }
    if Self.isDenied(status) {
      isTellingLocationOff = true
      return false
    }
    return true
  }

  private func didChangeAuthorization(_ status: CLAuthorizationStatus) {
    isLocationDenied = Self.isDenied(status)
    // With the switch of the whole watch off it is denied too.
    mayLocate = Self.isAllowed(status)
    Task { isLocationSwitchedOff = await !Self.areLocationServicesOn() }
    updateLocating()
    // Told also at the launch, before any answer.
    if status == .notDetermined {
      return
    }
    let action = afterLocation
    afterLocation = nil
    if isLocationDenied {
      return
    }
    isTellingLocationOff = false
    // Asked before the access was given: asked again, so that the positions come now.
    if isLocationRunning {
      locationManager.startUpdatingLocation()
    }
    action?()
  }

  /// A navigation starts: without location access it would show nothing, the note tells why.
  func tellLocationOffIfDenied() {
    if isLocationDenied {
      isTellingLocationOff = true
    }
  }

  /// The note was read: the system asks for the position when allowed, else the map goes on without it.
  func answerLocation(allow: Bool) {
    // The sheet's own dismissal, after its answer.
    guard isAskingLocation else { return }
    isAskingLocation = false
    if allow {
      locationManager.requestWhenInUseAuthorization()
    } else {
      afterLocation = nil
    }
  }

  /// The note was read: the system asks for the motion when allowed; else the positions do not pause on rests
  /// until the app starts anew.
  func answerMotion(allow: Bool) {
    isAskingMotion = false
    hasAnsweredMotion = true
    isMotionDeclined = !allow
    updateMotion()
  }
}

extension MapModel: CLLocationManagerDelegate {
  /// Access given or taken in the Settings while the app runs (F3).
  nonisolated func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
    let status = manager.authorizationStatus
    Task { @MainActor in self.didChangeAuthorization(status) }
  }

  nonisolated func locationManager(_: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
    // A bad one is dropped alone.
    let known = locations.filter { $0.horizontalAccuracy >= 0 }.sorted { $0.timestamp < $1.timestamp }
    guard !known.isEmpty else { return }
    Task { @MainActor in self.didUpdate(known) }
  }

  nonisolated func locationManager(_: CLLocationManager, didUpdateHeading newHeading: CLHeading) {
    guard newHeading.headingAccuracy >= 0 else { return }
    let heading = newHeading.trueHeading >= 0 ? newHeading.trueHeading : newHeading.magneticHeading
    Task { @MainActor in
      guard self.isHeadingRunning else { return }
      self.endPause()
      self.positionHeading.addCompass(heading)
      self.updateMapHeading()
      self.moveShown()
    }
  }

  nonisolated func locationManager(_: CLLocationManager, didFailWithError error: Error) {
    Logger(subsystem: "app.organicmaps.watch", category: "location")
      .warning("Location error: \(error.localizedDescription)")
  }
}

/// Each position without a distance filter, for its accuracy only (WatchPowerPlan.followsAccuracy).
private final class AccuracyFollower: NSObject, CLLocationManagerDelegate {
  private let manager = CLLocationManager()
  private var isRunning = false
  var onLocation: (@MainActor (CLLocation) -> Void)?

  override init() {
    super.init()
    manager.delegate = self
    manager.activityType = .fitness
    manager.distanceFilter = kCLDistanceFilterNone
  }

  func setRunning(_ runs: Bool, accuracy: CLLocationAccuracy) {
    manager.desiredAccuracy = accuracy
    guard runs != isRunning else { return }
    isRunning = runs
    if runs {
      manager.startUpdatingLocation()
    } else {
      manager.stopUpdatingLocation()
    }
  }

  /// Asked before the access was given: asked again, so that the positions come now.
  func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
    if isRunning {
      manager.startUpdatingLocation()
    }
  }

  func locationManager(_: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
    guard let location = locations.last, location.horizontalAccuracy >= 0 else { return }
    Task { @MainActor in self.onLocation?(location) }
  }
}

/// Moving and lost by a running workout's session (wearable::WorkoutSession::Snapshot), and its way of travel.
struct WorkoutMark: Equatable {
  var isMoving: Bool
  var isLost: Bool
  var isBicycle: Bool
}

extension simd_double3x3 {
  init(_ transform: CGAffineTransform) {
    self.init(columns: (SIMD3(transform.a, transform.b, 0), SIMD3(transform.c, transform.d, 0),
                        SIMD3(transform.tx, transform.ty, 1)))
  }

  func project(_ point: CGPoint) -> CGPoint {
    let projected = self * SIMD3(point.x, point.y, 1)
    // The core's kMinDepth: what is beside the camera or behind it goes far below, not over the map.
    let depth = max(projected.z, 0.1)
    return CGPoint(x: projected.x / depth, y: projected.y / depth)
  }
}

extension ProjectionTransform {
  /// SwiftUI's points are rows: its matrix is the transposed one.
  init(_ matrix: simd_double3x3) {
    self.init()
    (m11, m12, m13) = (matrix[0][0], matrix[0][1], matrix[0][2])
    (m21, m22, m23) = (matrix[1][0], matrix[1][1], matrix[1][2])
    (m31, m32, m33) = (matrix[2][0], matrix[2][1], matrix[2][2])
  }
}
