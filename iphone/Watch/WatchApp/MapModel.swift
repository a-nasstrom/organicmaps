import CoreLocation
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
    static let appearanceKey = "WatchMapAppearance"
    /// How often the automatic appearance checks the sun.
    static let appearanceCheckInterval: TimeInterval = 60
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
  @Published private(set) var hasMaps = true
  @Published private(set) var isFollowing = false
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
        requestRender()
        saveState()
      }
    }
  }

  let scale = WKInterfaceDevice.current().screenScale

  private(set) var center: CLLocationCoordinate2D
  private var hasSavedCenter: Bool
  private var sizePx: CGSize = .zero
  private(set) var myLocation: CLLocation?
  private var collectionTracks = [WatchMapTrack]()
  private var collectionBookmarks = [WatchMapBookmark]()
  private var highlightedTrail = [WatchMapTrack]()
  var onLocation: ((CLLocation) -> Void)?
  var onMapsChanged: ((WatchMapCore) -> Void)?
  private var isNavigating = false
  /// The style the core map has: outdoors and dark.
  private var appliedStyle: (outdoors: Bool, dark: Bool)?
  private var lastAppearanceCheck = Date.distantPast

  private let queue = DispatchQueue(label: "app.organicmaps.watch.render", qos: .userInitiated)
  private let core = Core()
  /// Set on the main thread once the core is loaded, for its pure methods.
  private var map: MWMWatchMap?
  private var isRendering = false
  private var needsRender = false
  private let locationManager = CLLocationManager()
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
    super.init()

    locationManager.delegate = self
    locationManager.desiredAccuracy = kCLLocationAccuracyBest
    locationManager.requestWhenInUseAuthorization()
    locationManager.startUpdatingLocation()

    let scale = scale
    let language = Locale.current.language.languageCode?.identifier ?? "en"
    let core = core
    let directory = WatchLibrary.mapsDirectory.path
    let hiking = showsHikingTrails, cycling = showsCyclingTrails, terrain = showsTerrain
    let terrainDirectory = WatchLibrary.terrainDirectory.path
    queue.async { [weak self] in
      let map = MWMWatchMap(scale: scale, language: language)
      map.registerMaps(inDirectory: directory)
      map.registerTerrain(inDirectory: terrainDirectory)
      map.setTrails(hiking: hiking, cycling: cycling)
      map.setTerrain(visible: terrain)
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
    isFollowing = false
    center = map.center(byDragging: center, zoom: zoom,
                        deltaPx: CGPoint(x: translation.width * scale, y: translation.height * scale))
    requestRender()
  }

  func zoomIn() {
    zoom = min(zoom.rounded() + 1, MWMWatchMap.maxZoom)
  }

  func showMyPosition() {
    isFollowing = true
    if let myLocation {
      center = myLocation.coordinate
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

  func saveState() {
    let defaults = UserDefaults.standard
    defaults.set(center.latitude, forKey: Constants.latitudeKey)
    defaults.set(center.longitude, forKey: Constants.longitudeKey)
    defaults.set(zoom, forKey: Constants.zoomKey)
  }

  // MARK: - Route, bookmarks and tracks

  func setRoute(_ state: WatchRouteState, isNew: Bool) {
    let latLons = state.polyline?.coordinates
    let core = core
    queue.async { core.map?.setRouteLatLons(latLons) }
    let startsNavigation = state.isNavigating && !isNavigating
    isNavigating = state.isNavigating
    if startsNavigation {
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
      bookmarks += collection.bookmarks.bookmarks.map {
        WatchMapBookmark(coordinate: CLLocationCoordinate2D(latitude: $0.latitude, longitude: $0.longitude),
                         argb: $0.color, name: $0.name)
      }
    }
    collectionTracks = tracks
    collectionBookmarks = bookmarks
    updateTracks()
  }

  /// A trail of the map data shown over the tracks, nil hides it.
  func highlight(trail lines: [WatchPolyline], argb: UInt32) {
    highlightedTrail = lines.map { WatchMapTrack(latLons: $0.coordinates, argb: argb) }
    updateTracks()
  }

  private func updateTracks() {
    let tracks = collectionTracks + highlightedTrail, bookmarks = collectionBookmarks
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

  private func requestRender() {
    guard map != nil, sizePx.width > 0 else { return }
    if isRendering {
      needsRender = true
      return
    }
    isRendering = true
    let center = center, zoom = zoom, sizePx = sizePx, location = myLocation, core = core
    queue.async { [weak self] in
      guard let map = core.map else { return }
      if let location {
        map.setMyPosition(location.coordinate, accuracy: location.horizontalAccuracy, visible: true)
      } else {
        map.setMyPosition(CLLocationCoordinate2D(), accuracy: 0, visible: false)
      }
      var pendingTiles = 0
      let frame = map.newFrame(withCenter: center, zoom: zoom, sizePx: sizePx, pendingTiles: &pendingTiles)
      DispatchQueue.main.async {
        guard let self else { return }
        self.frame = frame
        self.isRendering = false
        if self.needsRender {
          self.needsRender = false
          self.requestRender()
        } else if pendingTiles > 0 {
          self.renderPendingTile()
        }
      }
    }
  }

  private func renderPendingTile() {
    isRendering = true
    let core = core
    queue.async { [weak self] in
      core.map?.renderPendingTile()
      DispatchQueue.main.async {
        guard let self else { return }
        self.isRendering = false
        self.needsRender = false
        self.requestRender()
      }
    }
  }

  private func didUpdate(_ location: CLLocation) {
    let isFirst = myLocation == nil
    myLocation = location
    onLocation?(location)
    if appearance == .auto, Date.now.timeIntervalSince(lastAppearanceCheck) > Constants.appearanceCheckInterval {
      lastAppearanceCheck = .now
      applyStyle()
    }
    if isFollowing || (isFirst && !hasSavedCenter) {
      isFollowing = true
      center = location.coordinate
    }
    requestRender()
  }
}

extension MapModel: CLLocationManagerDelegate {
  nonisolated func locationManager(_: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
    guard let location = locations.last, location.horizontalAccuracy >= 0 else { return }
    Task { @MainActor in self.didUpdate(location) }
  }

  nonisolated func locationManager(_: CLLocationManager, didFailWithError error: Error) {
    Logger(subsystem: "app.organicmaps.watch", category: "location")
      .warning("Location error: \(error.localizedDescription)")
  }
}
