import Combine
import CoreLocation
import os
import SwiftUI

@main
struct OrganicMapsWatchApp: App {
  @StateObject private var app = AppModel()

  var body: some Scene {
    WindowGroup {
      RootScreen()
        .environmentObject(app)
        .environmentObject(app.map)
        .environmentObject(app.phone)
        .environmentObject(app.library)
        .environmentObject(app.navigator)
    }
  }
}

/// Screens pushed over the map.
enum Screen: Hashable {
  case menu
  case maps
  case phoneMaps
  case bookmarks
  case collection(UInt64)
  /// A bookmark or a track by its index in the collection.
  case bookmark(UInt64, Int)
  case track(UInt64, Int)
  case phoneBookmarks
  case trails
  /// A trail by its index in the last search.
  case trail(Int)
}

/// Connects the phone link, the stored data and the map.
@MainActor
final class AppModel: ObservableObject {
  let map = MapModel()
  let phone = PhoneLink()
  let library = WatchLibrary()
  let navigator = Navigator()
  @Published var path: [Screen] = []
  /// Phone maps and bookmark lists requested but not received yet.
  @Published private(set) var pendingMaps = Set<String>()
  @Published private(set) var pendingCollections = Set<UInt64>()
  /// Trails found around the user, nil while searching.
  @Published private(set) var trails: [WatchTrail]?

  private var subscriptions = Set<AnyCancellable>()

  init() {
    phone.onMapReceived = { [weak self] url, id in
      guard let self else { return }
      map.installMap(from: url, id: id) { [weak self] in
        self?.pendingMaps.remove(id)
        self?.library.reloadMaps()
      }
    }
    phone.onBookmarksReceived = { [weak self] bookmarks in
      self?.pendingCollections.remove(bookmarks.categoryId)
      self?.library.add(bookmarks)
    }
    library.$collections
      .sink { [weak self] in self?.map.setCollections($0) }
      .store(in: &subscriptions)
    map.onMapsChanged = { [weak self] core in self?.navigator.mapsDidChange(core) }
    map.onLocation = { [weak self] location in self?.navigator.update(location) }
    // A route built on the watch is shown instead of the phone's.
    var lastPolyline: WatchPolyline?
    phone.$routeState
      .combineLatest(navigator.$route, navigator.$phase)
      .map { phoneState, route, phase in
        route.map { WatchRouteState(polyline: $0, isNavigating: phase == .navigating) } ?? phoneState
      }
      .removeDuplicates()
      .sink { [weak self] state in
        let isNew = state.polyline != lastPolyline
        lastPolyline = state.polyline
        self?.map.setRoute(state, isNew: isNew)
      }
      .store(in: &subscriptions)
    phone.start()
  }

  /// Runs a request to the phone; failures are logged, the lists show what was received.
  func perform(_ request: () async throws -> Void) async {
    do {
      try await request()
    } catch {
      Logger(subsystem: "app.organicmaps.watch", category: "phone").warning("Request failed: \(error)")
    }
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

  func deleteMap(_ map: WatchLibrary.LocalMap) {
    self.map.deleteMap(map.url) { [weak self] in self?.library.reloadMaps() }
  }

  /// Closes the screens and builds a route from the user's position.
  func route(to name: String, latitude: Double, longitude: Double, type: WatchRouteType) {
    path.removeAll()
    navigator.build(to: Navigator.Destination(name: name,
                                              coordinate: CLLocationCoordinate2D(latitude: latitude,
                                                                                 longitude: longitude),
                                              type: type),
                    from: map.myLocation)
  }

  func findTrails() async {
    trails = nil
    let center = map.myLocation?.coordinate ?? map.center
    trails = await navigator.trails(near: center)
  }

  /// Shows the whole trail on the map in its color.
  func show(_ trail: WatchTrail) async {
    let lines = await navigator.lines(of: trail)
    guard !lines.isEmpty else { return }
    map.highlight(trail: lines, argb: trail.argb)
    showOnMap(lines.flatMap(\.latLons))
  }

  /// Guidance along the longest part of the trail from its end nearer to the user.
  func follow(_ trail: WatchTrail, type: WatchRouteType) async {
    let lines = await navigator.lines(of: trail)
    guard var line = lines.max(by: { $0.coordinates.count < $1.coordinates.count })?.latLons,
          let first = line.first, let last = line.last else { return }
    map.highlight(trail: lines, argb: trail.argb)
    if let location = map.myLocation {
      let distance = { (p: (Double, Double)) in
        location.distance(from: CLLocation(latitude: p.0, longitude: p.1))
      }
      if distance(last) < distance(first) {
        line.reverse()
      }
    }
    path.removeAll()
    navigator.follow(track: [WatchPolyline(latLons: line)], name: trail.name, type: type)
  }

  func follow(_ track: WatchBookmarks.Track, type: WatchRouteType) {
    path.removeAll()
    navigator.follow(track: track.parts, name: track.name, type: type)
  }

  /// Closes the screens and shows the points on the map.
  func showOnMap(_ latLons: [(Double, Double)]) {
    path.removeAll()
    if latLons.count == 1 {
      map.show(CLLocationCoordinate2D(latitude: latLons[0].0, longitude: latLons[0].1))
    } else {
      map.show(latLons)
    }
  }
}
