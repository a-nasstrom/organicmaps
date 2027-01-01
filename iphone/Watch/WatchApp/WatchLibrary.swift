import Foundation
import os

/// What is stored on the watch: map files and the bookmarks and tracks received from the phone.
@MainActor
final class WatchLibrary: ObservableObject {
  struct LocalMap: Identifiable, Hashable {
    /// The file name without extension.
    var id: String
    var name: String
    var sizeBytes: Int64
    var url: URL
  }

  struct Collection: Identifiable {
    var id: UInt64 { bookmarks.categoryId }
    var bookmarks: WatchBookmarks
    var isVisible: Bool
  }

  private enum Constants {
    static let mapNamesKey = "WatchMapNames"
    static let hiddenCollectionsKey = "WatchHiddenCollections"
    static let bookmarksDirectory = "Bookmarks"
  }

  @Published private(set) var maps: [LocalMap] = []

  /// The maps of countries and regions, without the world maps that come with them.
  var countryMaps: [LocalMap] {
    maps.filter { !AppModel.worldMaps.contains($0.id) }
  }

  @Published private(set) var collections: [Collection] = []

  static let mapsDirectory = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
  /// Terrain files for contour lines and hill shading, in "<version>/<id>.twm" as on the phone.
  nonisolated static let terrainDirectory = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0].appendingPathComponent("terrain", isDirectory: true)
  private let bookmarksDirectory = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
    .appendingPathComponent(Constants.bookmarksDirectory, isDirectory: true)
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "library")

  init() {
    reloadMaps()
    loadCollections()
  }

  // MARK: - Maps

  func reloadMaps() {
    let names = UserDefaults.standard.dictionary(forKey: Constants.mapNamesKey) as? [String: String] ?? [:]
    let files = (try? FileManager.default.contentsOfDirectory(at: Self.mapsDirectory,
                                                              includingPropertiesForKeys: [.fileSizeKey])) ?? []
    maps = files.filter { $0.pathExtension == "mwm" }.map { url in
      let id = url.deletingPathExtension().lastPathComponent
      let size = (try? url.resourceValues(forKeys: [.fileSizeKey]).fileSize).flatMap { Int64($0) } ?? 0
      return LocalMap(id: id, name: names[id] ?? id, sizeBytes: size, url: url)
    }.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
  }

  /// Keeps the phone's names of maps to show them for the received files.
  func rememberNames(of phoneMaps: [WatchPhoneMap]) {
    var names = UserDefaults.standard.dictionary(forKey: Constants.mapNamesKey) as? [String: String] ?? [:]
    for map in phoneMaps {
      names[map.id] = map.name
    }
    UserDefaults.standard.set(names, forKey: Constants.mapNamesKey)
    reloadMaps()
  }

  /// The name of a map on the watch or being downloaded, or of a terrain block being downloaded.
  func name(of id: String) -> String {
    if id.hasPrefix(MapDownloader.terrainPrefix) {
      return "\(L("watch_terrain")) \(id.dropFirst(MapDownloader.terrainPrefix.count))"
    }
    let names = UserDefaults.standard.dictionary(forKey: Constants.mapNamesKey) as? [String: String] ?? [:]
    return names[id] ?? id
  }

  /// Keeps the name of a map downloaded on the watch.
  func rememberName(_ name: String, of id: String) {
    var names = UserDefaults.standard.dictionary(forKey: Constants.mapNamesKey) as? [String: String] ?? [:]
    names[id] = name
    UserDefaults.standard.set(names, forKey: Constants.mapNamesKey)
  }

  static func mapURL(id: String) -> URL {
    mapsDirectory.appendingPathComponent(id).appendingPathExtension("mwm")
  }

  // MARK: - Bookmarks and tracks

  /// The phone numbers its lists anew on each launch, as they are stored as KML text; a list is known by its
  /// name, which the phone keeps unique. The watch's own list is not one of them.
  func collection(named name: String) -> Collection? {
    collections.first { $0.id != Self.myPlacesId && $0.bookmarks.name == name }
  }

  /// A list received from the phone.
  func add(_ received: WatchBookmarks) {
    // A list already here keeps its number; a new one gets a number no other list here has, the phone's
    // being of another launch.
    var bookmarks = received
    if let same = collection(named: received.name) {
      bookmarks.categoryId = same.id
    } else if received.categoryId == Self.myPlacesId || collections.contains(where: { $0.id == received.categoryId }) {
      repeat {
        bookmarks.categoryId = UInt64.random(in: 1 << 32 ..< 1 << 62)
      } while collections.contains {
        $0.id == bookmarks.categoryId
      }
    }
    store(bookmarks)
  }

  /// A list of the watch changed, under its own number: the watch's places are not matched by name with
  /// the phone's lists, whose default one has the same name. What came to a list `shows` it on the map; one that lost
  /// something stays as it was.
  private func store(_ bookmarks: WatchBookmarks, shows: Bool = true) {
    do {
      try FileManager.default.createDirectory(at: bookmarksDirectory, withIntermediateDirectories: true)
      try WatchProtocol.encode(bookmarks).write(to: url(of: bookmarks.categoryId), options: .atomic)
    } catch {
      logger.error("Cannot save bookmarks: \(error.localizedDescription)")
    }
    if let index = collections.firstIndex(where: { $0.id == bookmarks.categoryId }) {
      collections[index].bookmarks = bookmarks
    } else {
      collections.append(Collection(bookmarks: bookmarks, isVisible: true))
      collections.sort(by: Self.isBefore)
    }
    if shows {
      setVisible(true, collection: bookmarks.categoryId)
    }
  }

  func remove(collection id: UInt64) {
    try? FileManager.default.removeItem(at: url(of: id))
    collections.removeAll { $0.id == id }
  }

  func setVisible(_ visible: Bool, collection id: UInt64) {
    guard let index = collections.firstIndex(where: { $0.id == id }) else { return }
    collections[index].isVisible = visible
    let hidden = collections.filter { !$0.isVisible }.map { String($0.id) }
    UserDefaults.standard.set(hidden, forKey: Constants.hiddenCollectionsKey)
  }

  /// As the phone's "Show all" and "Hide all" of the lists.
  func setAllVisible(_ visible: Bool) {
    for collection in collections {
      setVisible(visible, collection: collection.id)
    }
  }

  /// Bookmarks and tracks saved on the watch, as the phone's default list.
  static let myPlacesId: UInt64 = 0x4F4D_5741_5443_4800

  /// The phone's color of new bookmarks and of recorded tracks.
  private static let bookmarkColor: UInt32 = 0xFFE5_1B23
  private static let trackColor: UInt32 = 0xFFFF_9800

  private var myPlaces: WatchBookmarks {
    collections.first { $0.id == Self.myPlacesId }?.bookmarks
      ?? WatchBookmarks(categoryId: Self.myPlacesId, name: L("core_my_places"), bookmarks: [], tracks: [])
  }

  /// Saved on the watch, as the phone's "Save" of a place.
  func isSaved(_ latitude: Double, _ longitude: Double) -> Bool {
    myPlaces.bookmarks.contains { Self.isSame($0, latitude, longitude) }
  }

  func save(name: String, latitude: Double, longitude: Double) {
    var places = myPlaces
    places.bookmarks.append(.init(name: name, latitude: latitude, longitude: longitude, color: Self.bookmarkColor))
    store(places)
  }

  func unsave(_ latitude: Double, _ longitude: Double) {
    var places = myPlaces
    places.bookmarks.removeAll { Self.isSame($0, latitude, longitude) }
    store(places, shows: false)
  }

  func removeBookmark(at index: Int, collection id: UInt64) {
    guard var bookmarks = collections.first(where: { $0.id == id })?.bookmarks,
          bookmarks.bookmarks.indices.contains(index) else { return }
    bookmarks.bookmarks.remove(at: index)
    store(bookmarks, shows: false)
  }

  func removeTrack(at index: Int, collection id: UInt64) {
    guard var bookmarks = collections.first(where: { $0.id == id })?.bookmarks,
          bookmarks.tracks.indices.contains(index) else { return }
    bookmarks.tracks.remove(at: index)
    store(bookmarks, shows: false)
  }

  /// A recorded way, as the phone saves a track recording: its stretches, the way not counted between them left out. Or
  /// a planned route.
  func save(parts: [WatchPolyline], name: String) {
    var places = myPlaces
    places.tracks.append(.init(name: name, color: Self.trackColor, parts: parts))
    store(places)
  }

  /// A track of the watch goes by this very line.
  func hasTrack(along line: WatchPolyline) -> Bool {
    myPlaces.tracks.contains { $0.parts.count == 1 && Self.isSame($0.parts[0], line) }
  }

  /// Within 2 m: the same route built again, back from another way of travel, ends a rounding off.
  private static func isSame(_ a: WatchPolyline, _ b: WatchPolyline) -> Bool {
    let epsilon = 2e-5
    return a.coordinates.count == b.coordinates.count && zip(a.latLons, b.latLons).allSatisfy {
      abs($0.0 - $1.0) < epsilon && abs($0.1 - $1.1) < epsilon
    }
  }

  private static func isSame(_ bookmark: WatchBookmarks.Bookmark, _ latitude: Double, _ longitude: Double) -> Bool {
    let epsilon = 1e-6
    return abs(bookmark.latitude - latitude) < epsilon && abs(bookmark.longitude - longitude) < epsilon
  }

  private func url(of id: UInt64) -> URL {
    bookmarksDirectory.appendingPathComponent("\(id).plist")
  }

  private func loadCollections() {
    let hidden = Set(UserDefaults.standard.stringArray(forKey: Constants.hiddenCollectionsKey) ?? [])
    let files = (try? FileManager.default.contentsOfDirectory(at: bookmarksDirectory,
                                                              includingPropertiesForKeys: nil)) ?? []
    collections = files.compactMap { url in
      guard let data = try? Data(contentsOf: url),
            let bookmarks = try? WatchProtocol.decode(WatchBookmarks.self, from: data) else { return nil }
      return Collection(bookmarks: bookmarks, isVisible: !hidden.contains(String(bookmarks.categoryId)))
    }.sorted(by: Self.isBefore)
  }

  /// My places first, then by name, as on Wear OS.
  private static func isBefore(_ a: Collection, _ b: Collection) -> Bool {
    if (a.id == myPlacesId) != (b.id == myPlacesId) { return a.id == myPlacesId }
    return a.bookmarks.name.localizedStandardCompare(b.bookmarks.name) == .orderedAscending
  }
}
