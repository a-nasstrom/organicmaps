import CoreLocation
import os
import SwiftUI
import WatchKit

/// Map state of the watch app. Frames are drawn on a serial queue; at most one job runs at a time and
/// tiles missing in a frame are rendered one by one, each followed by a new frame.
final class MapModel: NSObject, ObservableObject {
  private enum Constants {
    static let defaultZoom = 15.0
    static let myPositionZoom = 16.0
    static let latitudeKey = "WatchMapLatitude"
    static let longitudeKey = "WatchMapLongitude"
    static let zoomKey = "WatchMapZoom"
  }

  @Published private(set) var frame: CGImage?
  @Published private(set) var hasMaps = true
  @Published private(set) var isFollowing = false
  @Published var zoom: Double {
    didSet {
      if zoom != oldValue {
        requestRender()
        saveState()
      }
    }
  }

  let scale = WKInterfaceDevice.current().screenScale

  private var center: CLLocationCoordinate2D
  private var hasSavedCenter: Bool
  private var sizePx: CGSize = .zero
  private var myLocation: CLLocation?

  private let queue = DispatchQueue(label: "app.organicmaps.watch.render", qos: .userInitiated)
  /// Created on the queue; -centerByDragging: is pure and also used on the main thread.
  private var map: MWMWatchMap?
  private var isRendering = false
  private var needsRender = false
  private let locationManager = CLLocationManager()

  override init() {
    let defaults = UserDefaults.standard
    hasSavedCenter = defaults.object(forKey: Constants.latitudeKey) != nil
    center = CLLocationCoordinate2D(latitude: defaults.double(forKey: Constants.latitudeKey),
                                    longitude: defaults.double(forKey: Constants.longitudeKey))
    zoom = defaults.object(forKey: Constants.zoomKey) == nil ? Constants.defaultZoom
      : defaults.double(forKey: Constants.zoomKey)
    super.init()

    locationManager.delegate = self
    locationManager.desiredAccuracy = kCLLocationAccuracyBest
    locationManager.requestWhenInUseAuthorization()
    locationManager.startUpdatingLocation()

    let scale = scale
    let language = Locale.current.language.languageCode?.identifier ?? "en"
    queue.async { [weak self] in
      let map = MWMWatchMap(scale: scale, language: language)
      let documents = NSSearchPathForDirectoriesInDomains(.documentDirectory, .userDomainMask, true)[0]
      map.registerMaps(inDirectory: documents)
      let hasMaps = map.hasCountryMaps
      let mapsCenter = map.countryMapsCenter
      DispatchQueue.main.async {
        guard let self else { return }
        self.map = map
        self.hasMaps = hasMaps
        if !self.hasSavedCenter && self.myLocation == nil {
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
      if zoom < Constants.myPositionZoom {
        zoom = Constants.myPositionZoom
      }
      requestRender()
    }
  }

  func saveState() {
    let defaults = UserDefaults.standard
    defaults.set(center.latitude, forKey: Constants.latitudeKey)
    defaults.set(center.longitude, forKey: Constants.longitudeKey)
    defaults.set(zoom, forKey: Constants.zoomKey)
  }

  private func requestRender() {
    guard let map, sizePx.width > 0 else { return }
    if isRendering {
      needsRender = true
      return
    }
    isRendering = true
    let center = center, zoom = zoom, sizePx = sizePx, location = myLocation
    queue.async { [weak self] in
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
          self.renderPendingTile(map)
        }
      }
    }
  }

  private func renderPendingTile(_ map: MWMWatchMap) {
    isRendering = true
    queue.async { [weak self] in
      map.renderPendingTile()
      DispatchQueue.main.async {
        guard let self else { return }
        self.isRendering = false
        self.needsRender = false
        self.requestRender()
      }
    }
  }
}

extension MapModel: CLLocationManagerDelegate {
  func locationManager(_: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
    guard let location = locations.last, location.horizontalAccuracy >= 0 else { return }
    let isFirst = myLocation == nil
    myLocation = location
    if isFollowing || (isFirst && !hasSavedCenter) {
      isFollowing = true
      center = location.coordinate
    }
    requestRender()
  }

  func locationManager(_: CLLocationManager, didFailWithError error: Error) {
    Logger(subsystem: "app.organicmaps.watch", category: "location")
      .warning("Location error: \(error.localizedDescription)")
  }
}
