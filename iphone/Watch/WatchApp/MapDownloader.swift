import CoreLocation
import Foundation
import os
import WatchKit

/// Downloads maps on the watch from the Organic Maps servers, without the phone. Downloads run in a
/// background URLSession, so they go on while the app is in the background; every file is checked
/// against the catalog's hash before it is installed.
@MainActor
final class MapDownloader: NSObject, ObservableObject {
  enum State: Equatable {
    case downloading(progress: Double)
    case checking
    case failed
  }

  static let shared = MapDownloader()

  private enum Constants {
    static let sessionId = "app.organicmaps.watch.maps"
    static let downloadsDirectory = "MapDownloads"
    static let metaTimeout: TimeInterval = 10
  }

  /// Downloads over the watch's cellular connection too, as the phone's mobile data setting.
  nonisolated static let allowsCellularKey = "WatchMobileData"
  nonisolated static var allowsCellular: Bool {
    UserDefaults.standard.object(forKey: allowsCellularKey) as? Bool ?? true
  }

  /// Download ids of terrain blocks: the prefix and the block id, like "terrain/N45E012".
  nonisolated static let terrainPrefix = "terrain/"

  /// Maps and terrain blocks being downloaded or that failed, by download id.
  @Published private(set) var states: [String: State] = [:]
  /// A downloaded and checked map file, by id, to install.
  var onDownloaded: ((URL, String) -> Void)?
  /// A downloaded and checked terrain file, to install.
  var onTerrainDownloaded: ((URL, WatchTerrainBlock) -> Void)?

  /// Catalog work and hash checks run here.
  private let queue = DispatchQueue(label: "app.organicmaps.watch.catalog", qos: .userInitiated)
  private var catalog: WatchMapsCatalog?
  private var servers: [String]?
  /// The server index each map is being downloaded from; the next one is tried on failure.
  private var serverIndex: [String: Int] = [:]
  private var backgroundTasks: [WKURLSessionRefreshBackgroundTask] = []
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "download")

  private lazy var session: URLSession = {
    let configuration = URLSessionConfiguration.background(withIdentifier: Constants.sessionId)
    configuration.sessionSendsLaunchEvents = true
    configuration.isDiscretionary = false
    return URLSession(configuration: configuration, delegate: self, delegateQueue: nil)
  }()

  override private init() {
    super.init()
    // Downloads started before the app was closed go on.
    session.getAllTasks { tasks in
      let ids = tasks.compactMap(\.taskDescription)
      Task { @MainActor in
        for id in ids where self.states[id] == nil {
          self.states[id] = .downloading(progress: 0)
        }
      }
    }
  }

  // MARK: - Catalog

  private func withCatalog<T: Sendable>(_ body: @escaping @Sendable (WatchMapsCatalog) -> T) async -> T {
    let catalog = catalog ?? WatchMapsCatalog(locale: Self.locale)
    self.catalog = catalog
    return await withCheckedContinuation { continuation in
      queue.async { continuation.resume(returning: body(catalog)) }
    }
  }

  var dataVersion: Int64 {
    get async { await withCatalog { $0.dataVersion } }
  }

  func children(of id: String?) async -> [WatchCatalogNode] {
    await withCatalog { $0.children(of: id) }
  }

  func search(_ query: String) async -> [WatchCatalogNode] {
    await withCatalog { $0.search(query, maxCount: 30) }
  }

  func map(at coordinate: CLLocationCoordinate2D) async -> WatchCatalogNode? {
    await withCatalog { $0.map(at: coordinate) }
  }

  func map(id: String) async -> WatchCatalogNode? {
    await withCatalog { $0.map(id: id) }
  }

  func node(id: String) async -> WatchCatalogNode? {
    await withCatalog { $0.node(id: id) }
  }

  /// The country of the map: its group, or the map itself when it is a whole country.
  func country(of mapId: String) async -> WatchCatalogNode? {
    await withCatalog { $0.country(of: mapId) }
  }

  /// The maps of a group, or the map itself.
  func maps(in id: String) async -> [WatchCatalogNode] {
    await withCatalog { $0.maps(in: id) }
  }

  /// The borders of the maps' regions, as rings of latitude and longitude floats.
  func borders(of mapIds: [String]) async -> [Data] {
    await withCatalog { catalog in mapIds.flatMap { catalog.borders(of: $0) } }
  }

  /// The terrain blocks of the maps, each once.
  func terrainBlocks(of mapIds: [String]) async -> [WatchTerrainBlock] {
    await withCatalog { catalog in
      var seen = Set<String>()
      return mapIds.flatMap { catalog.terrainBlocks(of: $0) }.filter { seen.insert($0.blockId).inserted }
    }
  }

  static func terrainId(_ block: WatchTerrainBlock) -> String {
    terrainPrefix + block.blockId
  }

  /// The language of the map names, like "ru" or "pt_BR".
  private static var locale: String {
    (Bundle.main.preferredLocalizations.first ?? "en").replacingOccurrences(of: "-", with: "_")
  }

  // MARK: - Downloads

  /// Terrain blocks for contour lines and hill shading, as the phone downloads them with maps.
  func download(terrain blocks: [WatchTerrainBlock]) {
    blocks.forEach { download(Self.terrainId($0)) }
  }

  /// A map, or a terrain block by its download id.
  func download(_ id: String) {
    guard states[id] == nil || states[id] == .failed else { return }
    states[id] = .downloading(progress: 0)
    serverIndex[id] = 0
    Task { await start(id) }
  }

  func cancel(_ id: String) {
    states[id] = nil
    session.getAllTasks { tasks in
      tasks.filter { $0.taskDescription == id }.forEach { $0.cancel() }
    }
  }

  private func start(_ id: String) async {
    let servers = await loadServers()
    let index = serverIndex[id] ?? 0
    guard index < servers.count else {
      states[id] = .failed
      return
    }
    let path = await withCatalog { catalog in
      id.hasPrefix(Self.terrainPrefix) ? catalog.terrainBlock(id: String(id.dropFirst(Self.terrainPrefix.count)))?.fileUrl
        : catalog.fileUrl(of: id)
    }
    guard let path, let url = URL(string: servers[index] + path) else {
      states[id] = .failed
      return
    }
    logger.info("Downloading \(id) from \(url.absoluteString)")
    var request = URLRequest(url: url)
    request.allowsCellularAccess = Self.allowsCellular
    let task = session.downloadTask(with: request)
    task.taskDescription = id
    task.resume()
  }

  /// Servers from the meta server, as the phone gets them, or the built-in ones.
  private func loadServers() async -> [String] {
    if let servers {
      return servers
    }
    var answer: Data?
    if let url = URL(string: WatchMapsCatalog.metaServerURL) {
      var request = URLRequest(url: url, timeoutInterval: Constants.metaTimeout)
      await request.setValue(String(dataVersion), forHTTPHeaderField: "X-OM-DataVersion")
      request.setValue(Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String,
                       forHTTPHeaderField: "X-OM-AppVersion")
      answer = try? await URLSession.shared.data(for: request).0
    }
    let servers = WatchMapsCatalog.servers(fromMetaAnswer: answer)
    self.servers = servers
    return servers
  }

  private func didDownload(_ id: String, file: URL?) {
    guard states[id] != nil else {
      file.map { try? FileManager.default.removeItem(at: $0) }
      return
    }
    guard let file else {
      retry(id)
      return
    }
    states[id] = .checking
    Task {
      let path = file.path
      let block = id.hasPrefix(Self.terrainPrefix)
        ? await withCatalog { $0.terrainBlock(id: String(id.dropFirst(Self.terrainPrefix.count))) } : nil
      let isValid = await withCatalog { catalog in
        if let block {
          catalog.check(terrainFile: path, block: block)
        } else {
          catalog.check(file: path, map: id)
        }
      }
      guard states[id] == .checking else { return }
      if isValid {
        states[id] = nil
        if let block {
          onTerrainDownloaded?(file, block)
        } else {
          onDownloaded?(file, id)
        }
      } else {
        try? FileManager.default.removeItem(at: file)
        retry(id)
      }
    }
  }

  private func retry(_ id: String) {
    let next = (serverIndex[id] ?? 0) + 1
    serverIndex[id] = next
    guard next < (servers?.count ?? 0) else {
      logger.warning("Cannot download \(id)")
      states[id] = .failed
      return
    }
    states[id] = .downloading(progress: 0)
    Task { await start(id) }
  }

  /// Keeps the system's background task until the session delivers its events.
  func handle(_ task: WKURLSessionRefreshBackgroundTask) {
    _ = session
    backgroundTasks.append(task)
  }

  private func finishBackgroundTasks() {
    backgroundTasks.forEach { $0.setTaskCompletedWithSnapshot(false) }
    backgroundTasks.removeAll()
  }
}

extension MapDownloader: URLSessionDownloadDelegate {
  nonisolated func urlSession(_: URLSession, downloadTask: URLSessionDownloadTask, didWriteData _: Int64,
                              totalBytesWritten: Int64, totalBytesExpectedToWrite: Int64) {
    guard let id = downloadTask.taskDescription, totalBytesExpectedToWrite > 0 else { return }
    let progress = Double(totalBytesWritten) / Double(totalBytesExpectedToWrite)
    Task { @MainActor in
      if case .downloading = self.states[id] {
        self.states[id] = .downloading(progress: progress)
      }
    }
  }

  nonisolated func urlSession(_: URLSession, downloadTask: URLSessionDownloadTask,
                              didFinishDownloadingTo location: URL) {
    guard let id = downloadTask.taskDescription else { return }
    // The file is deleted when this method returns.
    var file: URL?
    if (downloadTask.response as? HTTPURLResponse)?.statusCode == 200 {
      let directory = FileManager.default.temporaryDirectory
        .appendingPathComponent(Constants.downloadsDirectory, isDirectory: true)
      let url = directory.appendingPathComponent(id.replacingOccurrences(of: "/", with: "_")).appendingPathExtension("tmp")
      do {
        try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        try? FileManager.default.removeItem(at: url)
        try FileManager.default.moveItem(at: location, to: url)
        file = url
      } catch {
        Logger(subsystem: "app.organicmaps.watch", category: "download")
          .error("Cannot keep the downloaded \(id): \(error.localizedDescription)")
      }
    }
    Task { @MainActor in self.didDownload(id, file: file) }
  }

  nonisolated func urlSession(_: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
    guard let id = task.taskDescription, let error else { return }
    if (error as? URLError)?.code == .cancelled {
      return
    }
    Logger(subsystem: "app.organicmaps.watch", category: "download")
      .warning("Download of \(id) failed: \(error.localizedDescription)")
    Task { @MainActor in self.didDownload(id, file: nil) }
  }

  nonisolated func urlSessionDidFinishEvents(forBackgroundURLSession _: URLSession) {
    Task { @MainActor in self.finishBackgroundTasks() }
  }
}
