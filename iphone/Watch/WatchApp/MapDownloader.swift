import CoreLocation
import Foundation
import os
import WatchKit

/// Downloads maps on the watch from the Organic Maps servers, without the phone. Downloads run in a
/// background URLSession, so they go on while the app is in the background; every file is checked
/// against the catalog's hash before it is installed.
///
/// The core decides, as on Wear OS (wearable::map_download): whether downloads fit on the disk with its
/// reserve, what a failure is and whether the next server is tried. A disk filled meanwhile ends a download
/// before it is full and drops its partial file; a network lost keeps the session's resume data, and a retry
/// continues from there.
@MainActor
final class MapDownloader: NSObject, ObservableObject {
  enum State: Equatable {
    case downloading(progress: Double)
    case checking
    case failed
  }

  /// Why a download failed: the core's cause, the bytes to free on a full disk.
  struct Failure: Equatable {
    let reason: DownloadFailure
    let missingBytes: Int64

    /// The core offers no retry when the servers have no such file.
    var canRetry: Bool { WatchMapsCatalog.canRetry(reason) }

    /// The core's text for the cause.
    var text: String {
      let text = L(WatchMapsCatalog.key(of: reason))
      return reason == .noSpace ? String(format: text, missingBytes.formatted(.byteCount(style: .file))) : text
    }
  }

  /// A download by the name its row shows.
  struct Named: Equatable {
    let id: String
    let name: String
  }

  static let shared = MapDownloader()

  private enum Constants {
    static let sessionId = "app.organicmaps.watch.maps"
    static let wifiSessionId = "app.organicmaps.watch.maps.wifi"
    static let downloadsDirectory = "MapDownloads"
    static let metaTimeout: TimeInterval = 10
  }

  /// Maps and terrain over mobile data too, the watch's own or the phone's.
  nonisolated static let mobileDataKey = "WatchMobileData"
  nonisolated static var allowsMobileData: Bool {
    UserDefaults.standard.object(forKey: mobileDataKey) as? Bool ?? true
  }

  /// Download ids of terrain blocks: the prefix and the block id, like "terrain/N45E012".
  nonisolated static let terrainPrefix = "terrain/"

  /// Maps and terrain blocks being downloaded or that failed, by download id.
  @Published private(set) var states: [String: State] = [:] {
    didSet { listen() }
  }

  /// Why each failed download failed.
  @Published private(set) var failures: [String: Failure] = [:]
  /// The download a tap would cancel, until the answer (CancelDownloadDialog).
  @Published var cancelling: Named?
  /// The downloads going on without a byte for so long that they wait for a network they may use, told so (the core's
  /// state): the system goes on with them by itself, and says nothing of it for a background session.
  @Published private(set) var silent: Set<String> = []
  /// How long each has been without a byte while the app runs, in seconds.
  private var silence: [String: TimeInterval] = [:]
  private var listening: Task<Void, Never>?
  /// A downloaded and checked map file, by id, to install. Not set in a background relaunch, which makes only the
  /// downloader: the file is then put in place without the map (putInPlace).
  var onDownloaded: ((URL, String) -> Void)?

  /// A downloaded and checked terrain file, to install; as onDownloaded.
  var onTerrainDownloaded: ((URL, WatchTerrainBlock) -> Void)?

  /// Downloads the user cancelled in this run: a file that still comes for one is dropped, not adopted.
  private var cancelled: Set<String> = []

  /// Catalog work and hash checks run here.
  private let queue = DispatchQueue(label: "app.organicmaps.watch.catalog", qos: .userInitiated)
  private var catalog: WatchMapsCatalog?
  private var servers: [String]?
  /// The server index each map is being downloaded from; the next one is tried on failure.
  private var serverIndex: [String: Int] = [:]
  /// What the attempts on the servers ended with, combined by the core.
  private var attempts: [String: DownloadFailure] = [:]
  /// The sizes of the files and what came of them, for the space the downloads going on still need.
  private(set) var expectedBytes: [String: Int64] = [:]
  private var writtenBytes: [String: Int64] = [:]
  /// Of a download that lost its network: where the session continues it and how much had come. Kept in a file
  /// named by the core's partial name, which holds the version and the size of the file it belongs to, so that a
  /// retry after the app was closed continues it too and one of another catalog's file is never used. It is read
  /// once: deleted as it is read.
  private struct Resume: Codable {
    let data: Data
    let writtenBytes: Int64
  }

  /// The partial name of each download, from the catalog.
  private var partialNames: [String: String] = [:]

  private var backgroundTasks: [WKURLSessionRefreshBackgroundTask] = []
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "download")

  /// A session for each choice of the networks: a request, and the data to resume it, would keep the choice it was made
  /// with, a session holds for whatever goes on in it.
  private lazy var anySession = makeSession(Constants.sessionId, allowsMobileData: true)
  private lazy var wifiSession = makeSession(Constants.wifiSessionId, allowsMobileData: false)
  private var session: URLSession { Self.allowsMobileData ? anySession : wifiSession }

  private func makeSession(_ id: String, allowsMobileData: Bool) -> URLSession {
    let configuration = URLSessionConfiguration.background(withIdentifier: id)
    configuration.sessionSendsLaunchEvents = true
    configuration.isDiscretionary = false
    configuration.allowsCellularAccess = allowsMobileData
    // The phone's link while the phone is on mobile data.
    configuration.allowsExpensiveNetworkAccess = allowsMobileData
    return URLSession(configuration: configuration, delegate: self, delegateQueue: nil)
  }

  override private init() {
    super.init()
    // Downloads started before the app was closed go on.
    Task {
      let running = await (anySession.allTasks + wifiSession.allTasks).filter { $0.taskDescription != nil }
      for task in running {
        guard let id = task.taskDescription, states[id] == nil else { continue }
        let (expected, received) = (task.countOfBytesExpectedToReceive, task.countOfBytesReceived)
        states[id] = .downloading(progress: expected > 0 ? Double(received) / Double(expected) : 0)
        expectedBytes[id] = expected
        writtenBytes[id] = received
      }
      let ids = Set(running.compactMap(\.taskDescription))
      await sizeUnanswered(ids)
      await findKeptDownloads(running: ids)
      findFinishedDownloads(tasks: ids)
      // The app was closed as they moved.
      mobileDataChanged()
    }
  }

  /// The server's answer tells the size of a file; one that waits for its network has had none.
  private func sizeUnanswered(_ ids: Set<String>) async {
    let unknown = ids.filter { (expectedBytes[$0] ?? 0) <= 0 }
    guard !unknown.isEmpty else { return }
    let sizes = await withCatalog { catalog in unknown.map { ($0, Self.size(of: $0, in: catalog)) } }
    for (id, size) in sizes where isDownloading(id) && (expectedBytes[id] ?? 0) <= 0 {
      objectWillChange.send()
      expectedBytes[id] = size
    }
  }

  // MARK: - Network

  /// The choice of "Maps over mobile data" changed: the downloads going on, those that wait too, go on by the new one at
  /// once, from where they are.
  func mobileDataChanged() {
    // The words of those that wait.
    objectWillChange.send()
    let left = Self.allowsMobileData ? wifiSession : anySession
    Task {
      for case let task as URLSessionDownloadTask in await left.allTasks {
        // A whole file is about to come.
        guard let id = task.taskDescription, isDownloading(id),
              task.countOfBytesReceived == 0 || task.countOfBytesReceived != task.countOfBytesExpectedToReceive
        else { continue }
        await move(id, resumeData: task.cancelByProducingResumeData())
      }
    }
  }

  private func move(_ id: String, resumeData data: Data?) async {
    if data != nil, partialNames[id] == nil {
      // Not known of a download started before the app was closed.
      partialNames[id] = await withCatalog { $0.partialName(of: id) }
    }
    // Cancelled meanwhile.
    guard isDownloading(id) else {
      data.map(discard)
      return
    }
    if let data {
      keepResume(id, data)
    } else {
      states[id] = .downloading(progress: 0)
    }
    await start(id)
  }

  /// A task made of the resume data and cancelled makes the session delete the partial file.
  private func discard(_ resumeData: Data) {
    session.downloadTask(withResumeData: resumeData).cancel()
  }

  /// Counts the silence of the downloads while there are any; not by the clock, the app may be suspended.
  private func listen() {
    guard listening == nil, states.keys.contains(where: isDownloading) else { return }
    listening = Task {
      let step: TimeInterval = 1
      while true {
        let ids = states.keys.filter(isDownloading)
        silence = Dictionary(uniqueKeysWithValues: ids.map { ($0, silence[$0] ?? 0) })
        tellSilent()
        if ids.isEmpty { break }
        try? await Task.sleep(for: .seconds(step))
        silence = silence.mapValues { $0 + step }
      }
      listening = nil
    }
  }

  private func tellSilent() {
    let now = Set(silence.filter { WatchMapsCatalog.isSilent(after: $0.value) }.keys)
    if silent != now {
      silent = now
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

  /// A map's localized name; for a file the catalog does not know, its words.
  func name(of id: String) async -> String {
    await withCatalog { $0.name(of: id) }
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

  /// Being downloaded or checked, not failed.
  func isActive(_ id: String) -> Bool {
    states[id] != nil && states[id] != .failed
  }

  /// Its file is coming: no longer when it is being checked.
  func isDownloading(_ id: String) -> Bool {
    if case .downloading = states[id] { true } else { false }
  }

  /// A map, or a terrain block by its download id; a failed one again, continued where it can be.
  func download(_ id: String) {
    guard !isActive(id) else { return }
    cancelled.remove(id)
    states[id] = .downloading(progress: 0)
    failures[id] = nil
    attempts[id] = nil
    serverIndex[id] = 0
    Task { await start(id) }
  }

  /// A download stopped; the session drops its partial file.
  func cancel(_ id: String) {
    forget(id)
    cancelled.insert(id)
    for session in [anySession, wifiSession] {
      session.getAllTasks { tasks in
        tasks.filter { $0.taskDescription == id }.forEach { $0.cancel() }
      }
    }
  }

  /// A failed download no longer listed.
  func dismiss(_ id: String) {
    forget(id)
  }

  /// Downloads that do not fit: failed at once, with the bytes to free.
  func refuse(_ ids: [String], missingBytes: Int64) {
    for id in ids where !isActive(id) {
      states[id] = .failed
      failures[id] = Failure(reason: .noSpace, missingBytes: missingBytes)
    }
  }

  /// What a download of maps or terrain blocks brings (the core's download set) and the bytes to free so that it
  /// fits with the rest of the downloads going on; 0 when it fits. `present`: the maps usable on the watch.
  func downloadSet(_ ids: [String], present: Set<String>) async -> (WatchDownloadSet, Int64) {
    let asked = ids.filter { !isActive($0) }
    let busy = present.union(states.keys.filter(isActive))
    let kept = keptBytes()
    let pending = remainingBytes()
    let set = await withCatalog { catalog in
      catalog.downloadSet(of: asked, present: busy, kept: kept, terrainDirectory: WatchLibrary.terrainDirectory.path)
    }
    return (set, WatchMapsCatalog.missingBytes(set.restBytes + pending, free: Self.freeBytes))
  }

  /// The size each row of the catalog shows, by node id: what a download of it would fetch and store, the world maps
  /// and the terrain with it (the core's, as the free-space check counts it). `present`: the maps usable on the watch.
  func shownSizes(of ids: [String], present: Set<String>) async -> [String: Int64] {
    let busy = present.union(states.keys.filter(isActive))
    return await withCatalog { catalog in
      Dictionary(ids.map { ($0, catalog.shownSize(of: $0, present: busy,
                                                  terrainDirectory: WatchLibrary.terrainDirectory.path)) },
      uniquingKeysWith: { first, _ in first })
    }
  }

  /// Starts the files of a download set that are not being downloaded.
  func start(_ set: WatchDownloadSet) {
    for (id, size) in zip(set.downloadIds, set.sizes) where !isActive(id) {
      expectedBytes[id] = size.int64Value
      download(id)
    }
  }

  /// What the downloads going on have left to download: they need it on the disk too.
  private func remainingBytes() -> Int64 {
    states.reduce(0) { sum, entry in
      guard case .downloading = entry.value else { return sum }
      return sum + max(0, (expectedBytes[entry.key] ?? 0) - (writtenBytes[entry.key] ?? 0))
    }
  }

  /// The bytes the kept resume data of failed downloads already holds: a retry downloads only the rest.
  private func keptBytes() -> [String: NSNumber] {
    var kept: [String: NSNumber] = [:]
    for (id, name) in partialNames where states[id] == .failed && !name.isEmpty {
      let resume = (try? Data(contentsOf: Self.resumeFile(named: name)))
        .flatMap { try? PropertyListDecoder().decode(Resume.self, from: $0) }
      if let resume {
        kept[id] = NSNumber(value: resume.writtenBytes)
      }
    }
    return kept
  }

  /// The free bytes of the disk the maps go to; -1 when they cannot be read (unknown to the core: the downloads go
  /// on, guarded by their check once per percent). The key for content the user asked for, important usage, is not
  /// available on watchOS.
  nonisolated static var freeBytes: Int64 {
    let documents = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    let capacity = try? documents.resourceValues(forKeys: [.volumeAvailableCapacityKey]).volumeAvailableCapacity
    return capacity.map(Int64.init) ?? -1
  }

  private nonisolated static func size(of id: String, in catalog: WatchMapsCatalog) -> Int64 {
    if id.hasPrefix(terrainPrefix) {
      return catalog.terrainBlock(id: String(id.dropFirst(terrainPrefix.count)))?.sizeBytes ?? 0
    }
    return catalog.map(id: id)?.sizeBytes ?? 0
  }

  /// Finished files and resume data wait here, out of tmp, which the system may empty while they wait (review 9), and
  /// out of the backup.
  private nonisolated static var downloadsDirectory: URL {
    FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
      .appendingPathComponent(Constants.downloadsDirectory, isDirectory: true)
  }

  private nonisolated static func makeDownloadsDirectory() throws {
    var directory = downloadsDirectory
    try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
    var values = URLResourceValues()
    values.isExcludedFromBackup = true
    try? directory.setResourceValues(values)
  }

  private static func resumeFile(named name: String) -> URL {
    downloadsDirectory.appendingPathComponent(name).appendingPathExtension("resume")
  }

  private func keepResume(_ id: String, _ data: Data) {
    guard let name = partialNames[id], !name.isEmpty,
          let encoded = try? PropertyListEncoder().encode(Resume(data: data, writtenBytes: writtenBytes[id] ?? 0))
    else { return }
    try? Self.makeDownloadsDirectory()
    try? encoded.write(to: Self.resumeFile(named: name))
  }

  /// The resume data kept for the download, deleted as it is read: it continues one attempt only.
  private func takeResume(_ id: String) -> Resume? {
    guard let name = partialNames[id], !name.isEmpty else { return nil }
    let file = Self.resumeFile(named: name)
    defer { try? FileManager.default.removeItem(at: file) }
    return (try? Data(contentsOf: file)).flatMap { try? PropertyListDecoder().decode(Resume.self, from: $0) }
  }

  private func dropResume(_ id: String) {
    if let name = partialNames[id], !name.isEmpty {
      try? FileManager.default.removeItem(at: Self.resumeFile(named: name))
    }
  }

  /// Downloads that lost their network before the app was closed: offered to be continued. Resume data of another
  /// catalog's file, or of a download that goes on, is deleted.
  private func findKeptDownloads(running: Set<String>) async {
    let files = (try? FileManager.default.contentsOfDirectory(at: Self.downloadsDirectory,
                                                              includingPropertiesForKeys: nil)) ?? []
    for file in files where file.pathExtension == "resume" {
      let name = file.deletingPathExtension().lastPathComponent
      let id = await withCatalog { $0.downloadId(ofPartial: name) }
      guard let id, !running.contains(id), states[id] == nil else {
        try? FileManager.default.removeItem(at: file)
        continue
      }
      partialNames[id] = name
      states[id] = .failed
      failures[id] = Failure(reason: .interrupted, missingBytes: 0)
    }
  }

  /// Files the system finished while the app was not running: taken as Wear OS takes its partial files, checked
  /// against the catalog and installed (the core names them). Called once the session reported its tasks; the core
  /// decides (LaunchFile): a file whose task the session still knows, running or finishing as the app launched, is
  /// left to the session's own event, never deleted; only files of an older scheme are.
  private func findFinishedDownloads(tasks: Set<String>) {
    let files = (try? FileManager.default.contentsOfDirectory(at: Self.downloadsDirectory,
                                                              includingPropertiesForKeys: nil)) ?? []
    for file in files where file.pathExtension != "resume" {
      let taken = Set(states.keys)
      switch WatchMapsCatalog.launchFile(named: file.lastPathComponent, tasks: tasks, taken: taken) {
      case .adopt:
        guard let id = WatchMapsCatalog.downloadId(ofFinished: file.lastPathComponent) else { continue }
        logger.info("Adopting \(id), finished while the app was not running")
        check(id, file: file, isAdopted: true)
      case .leave:
        continue
      case .delete:
        try? FileManager.default.removeItem(at: file)
      @unknown default:
        continue
      }
    }
  }

  /// A checked file without the app's installer (review 9 P1-7: a background relaunch makes only the downloader): put
  /// where the installer puts it. Nothing reads the maps meanwhile; the map registers them as it is made, and the list
  /// of maps reads them, so the map is on the watch at once when the app opens.
  private func putInPlace(_ file: URL, id: String, block: WatchTerrainBlock?) {
    let destination = block.map { WatchLibrary.terrainDirectory.appendingPathComponent($0.localPath) }
      ?? WatchLibrary.mapURL(id: id)
    do {
      try FileManager.default.createDirectory(at: destination.deletingLastPathComponent(),
                                              withIntermediateDirectories: true)
      // An older file stays until the new one replaces it.
      if FileManager.default.fileExists(atPath: destination.path) {
        _ = try FileManager.default.replaceItemAt(destination, withItemAt: file)
      } else {
        try FileManager.default.moveItem(at: file, to: destination)
      }
      logger.info("Installed \(id) without the app")
    } catch {
      logger.error("Cannot install \(id): \(error.localizedDescription)")
    }
  }

  private func forget(_ id: String) {
    states[id] = nil
    failures[id] = nil
    attempts[id] = nil
    dropResume(id)
    partialNames[id] = nil
    expectedBytes[id] = nil
    writtenBytes[id] = nil
  }

  private func start(_ id: String) async {
    let servers = await loadServers()
    // Cancelled meanwhile.
    guard isActive(id) else { return }
    let index = serverIndex[id] ?? 0
    guard index < servers.count else {
      fail(id, attempts[id] ?? .interrupted)
      return
    }
    let (path, size, partialName) = await withCatalog { catalog in
      (id.hasPrefix(Self.terrainPrefix)
        ? catalog.terrainBlock(id: String(id.dropFirst(Self.terrainPrefix.count)))?.fileUrl
        : catalog.fileUrl(of: id), Self.size(of: id, in: catalog), catalog.partialName(of: id))
    }
    guard isActive(id) else { return }
    guard let path, let url = URL(string: servers[index] + path) else {
      fail(id, .notOnServer)
      return
    }
    expectedBytes[id] = size
    partialNames[id] = partialName
    let resume = takeResume(id)
    if let resume {
      writtenBytes[id] = resume.writtenBytes
    }
    // As each attempt starts: the download's own rest, the core's rule on both watches.
    let rest = resume == nil ? size : max(0, size - (writtenBytes[id] ?? 0))
    let free = Self.freeBytes
    guard WatchMapsCatalog.stillFits(rest, free: free) else {
      let missing = WatchMapsCatalog.missingBytes(rest, free: free)
      resume.map { discard($0.data) }
      fail(id, .noSpace, missingBytes: missing)
      return
    }
    let task: URLSessionDownloadTask
    if let resume {
      logger.info("Continuing \(id)")
      task = session.downloadTask(withResumeData: resume.data)
    } else {
      logger.info("Downloading \(id) from \(url.absoluteString)")
      writtenBytes[id] = 0
      task = session.downloadTask(with: url)
    }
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

  private func didDownload(_ id: String, file: URL?, httpStatus: Int, answer: DownloadAnswer) {
    // A download this run does not know was started before a relaunch: its file is taken, unless the user cancelled
    // it meanwhile.
    let isAdopted = states[id] == nil && !cancelled.contains(id) && file != nil
    // The launch pass took this file already (its task finished as the app launched): one check installs it; a second
    // one would install it twice.
    if file != nil, states[id] == .checking {
      return
    }
    guard isActive(id) || isAdopted else {
      file.map { try? FileManager.default.removeItem(at: $0) }
      return
    }
    guard let file else {
      if answer == .restart {
        // The resume data was not a part of the server's file: from the start, on the same server.
        dropResume(id)
        writtenBytes[id] = 0
        states[id] = .downloading(progress: 0)
        Task { await start(id) }
      } else {
        attemptFailed(id, WatchMapsCatalog.failure(httpStatus: httpStatus, offline: false, missingBytes: 0))
      }
      return
    }
    check(id, file: file, isAdopted: isAdopted)
  }

  /// A whole file checked against the catalog's hash, then installed. One adopted at a launch that is not the
  /// catalog's file is deleted, the map left to be downloaded again; one just downloaded tries the next server.
  private func check(_ id: String, file: URL, isAdopted: Bool) {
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
        if let block, let onTerrainDownloaded {
          onTerrainDownloaded(file, block)
        } else if block == nil, let onDownloaded {
          onDownloaded(file, id)
        } else {
          putInPlace(file, id: id, block: block)
        }
      } else if isAdopted {
        try? FileManager.default.removeItem(at: file)
        states[id] = nil
      } else {
        // A whole answer that is not the catalog's file: the next server, from the start.
        try? FileManager.default.removeItem(at: file)
        attemptFailed(id, WatchMapsCatalog.failure(httpStatus: 200, offline: false, missingBytes: 0))
      }
    }
  }

  /// The next server when the core says it can help; otherwise the download fails, kept to be continued when
  /// its network was lost.
  private func attemptFailed(_ id: String, _ attempt: DownloadFailure, resumeData data: Data? = nil,
                             receivedBytes: Int64? = nil, missingBytes: Int64 = 0) {
    guard isActive(id) else { return }
    let failure = WatchMapsCatalog.combine(attempts[id] ?? .none, attempt)
    attempts[id] = failure
    let next = (serverIndex[id] ?? 0) + 1
    if WatchMapsCatalog.triesNextServer(attempt), next < (servers?.count ?? 0) {
      serverIndex[id] = next
      writtenBytes[id] = 0
      states[id] = .downloading(progress: 0)
      Task { await start(id) }
      return
    }
    // The core's rule, as on Wear OS: kept to continue after a lost network or an interruption only.
    if WatchMapsCatalog.keepsPartial(attempt), let data {
      if let receivedBytes {
        writtenBytes[id] = receivedBytes
      }
      keepResume(id, data)
    } else {
      data.map(discard)
    }
    fail(id, failure, missingBytes: missingBytes)
  }

  private func fail(_ id: String, _ reason: DownloadFailure, missingBytes: Int64 = 0) {
    logger.warning("Cannot download \(id): \(reason.rawValue)")
    states[id] = .failed
    failures[id] = Failure(reason: reason, missingBytes: missingBytes)
  }

  /// A download ended for a full disk while it ran: the session drops its partial file.
  private func diskFilled(_ id: String, missingBytes: Int64) {
    guard isActive(id) else { return }
    fail(id, .noSpace, missingBytes: missingBytes)
  }

  /// Keeps the system's background task until the session delivers its events.
  func handle(_ task: WKURLSessionRefreshBackgroundTask) {
    _ = (anySession, wifiSession)
    backgroundTasks.append(task)
  }

  private func finishBackgroundTasks(of sessionId: String?) {
    let isDone = { (task: WKURLSessionRefreshBackgroundTask) in task.sessionIdentifier == sessionId }
    backgroundTasks.filter(isDone).forEach { $0.setTaskCompletedWithSnapshot(false) }
    backgroundTasks.removeAll(where: isDone)
  }
}

extension MapDownloader: URLSessionDownloadDelegate {
  nonisolated func urlSession(_: URLSession, downloadTask: URLSessionDownloadTask, didWriteData bytesWritten: Int64,
                              totalBytesWritten: Int64, totalBytesExpectedToWrite: Int64) {
    guard let id = downloadTask.taskDescription, totalBytesExpectedToWrite > 0 else { return }
    let progress = Double(totalBytesWritten) / Double(totalBytesExpectedToWrite)
    // Each percent the rest must still fit: other apps may fill the disk meanwhile.
    let remaining = totalBytesExpectedToWrite - totalBytesWritten
    if WatchMapsCatalog.isNewPercent(totalBytesWritten - bytesWritten, written: totalBytesWritten,
                                     total: totalBytesExpectedToWrite) {
      let free = Self.freeBytes
      if !WatchMapsCatalog.stillFits(remaining, free: free) {
        downloadTask.cancel()
        let missing = WatchMapsCatalog.missingBytes(remaining, free: free)
        Task { @MainActor in self.diskFilled(id, missingBytes: missing) }
        return
      }
    }
    Task { @MainActor in
      if case .downloading = self.states[id] {
        self.states[id] = .downloading(progress: progress)
        self.silence[id] = 0
        self.tellSilent()
        self.expectedBytes[id] = totalBytesExpectedToWrite
        self.writtenBytes[id] = totalBytesWritten
      }
    }
  }

  nonisolated func urlSession(_: URLSession, downloadTask: URLSessionDownloadTask,
                              didFinishDownloadingTo location: URL) {
    guard let id = downloadTask.taskDescription else { return }
    // The file is deleted when this method returns.
    var file: URL?
    let status = (downloadTask.response as? HTTPURLResponse)?.statusCode ?? 0
    // Continued from resume data, also before the app was closed: the session asks for a range, answered by 206.
    let isRange = downloadTask.currentRequest?.value(forHTTPHeaderField: "Range") != nil
    let answer = WatchMapsCatalog.answer(httpStatus: status, range: isRange)
    if answer == .fromStart || answer == .continues {
      // Named by the core, so that a launch after the app was gone finds it and installs it.
      let url = Self.downloadsDirectory.appendingPathComponent(WatchMapsCatalog.finishedName(of: id))
      do {
        try Self.makeDownloadsDirectory()
        try? FileManager.default.removeItem(at: url)
        try FileManager.default.moveItem(at: location, to: url)
        file = url
      } catch {
        Logger(subsystem: "app.organicmaps.watch", category: "download")
          .error("Cannot keep the downloaded \(id): \(error.localizedDescription)")
      }
    }
    Task { @MainActor in self.didDownload(id, file: file, httpStatus: status, answer: answer) }
  }

  nonisolated func urlSession(_: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
    guard let id = task.taskDescription, let error else { return }
    if (error as? URLError)?.code == .cancelled {
      return
    }
    Logger(subsystem: "app.organicmaps.watch", category: "download")
      .warning("Download of \(id) failed: \(error.localizedDescription)")
    let nsError = error as NSError
    let resume = nsError.userInfo[NSURLSessionDownloadTaskResumeData] as? Data
    let isDiskFull = Self.isDiskFull(nsError)
    let remaining = max(0, task.countOfBytesExpectedToReceive - task.countOfBytesReceived)
    // Told as no space only with bytes to free (the core's rule): a write error with room on the disk is not.
    let missing = isDiskFull ? WatchMapsCatalog.missingBytes(remaining, free: Self.freeBytes) : 0
    let attempt = WatchMapsCatalog.failure(httpStatus: (task.response as? HTTPURLResponse)?.statusCode ?? 0,
                                           offline: !isDiskFull && Self.isOffline(nsError), missingBytes: missing)
    let received = task.countOfBytesReceived
    Task { @MainActor in
      self.attemptFailed(id, attempt, resumeData: resume, receivedBytes: received, missingBytes: missing)
    }
  }

  /// A write that failed on a full disk.
  private nonisolated static func isDiskFull(_ error: NSError) -> Bool {
    if error.domain == NSURLErrorDomain,
       [NSURLErrorCannotWriteToFile, NSURLErrorCannotCreateFile].contains(error.code) {
      return true
    }
    if error.domain == NSPOSIXErrorDomain, error.code == Int(ENOSPC) {
      return true
    }
    if error.domain == NSCocoaErrorDomain, error.code == NSFileWriteOutOfSpaceError {
      return true
    }
    return (error.userInfo[NSUnderlyingErrorKey] as? NSError).map(isDiskFull) ?? false
  }

  /// A network that cannot be reached, or one that broke off mid-file; a timeout too.
  private nonisolated static func isOffline(_ error: NSError) -> Bool {
    guard error.domain == NSURLErrorDomain else { return false }
    return [NSURLErrorNotConnectedToInternet, NSURLErrorNetworkConnectionLost, NSURLErrorTimedOut,
            NSURLErrorCannotFindHost, NSURLErrorCannotConnectToHost, NSURLErrorDNSLookupFailed,
            NSURLErrorInternationalRoamingOff, NSURLErrorDataNotAllowed, NSURLErrorCallIsActive]
      .contains(error.code)
  }

  nonisolated func urlSessionDidFinishEvents(forBackgroundURLSession session: URLSession) {
    let id = session.configuration.identifier
    Task { @MainActor in self.finishBackgroundTasks(of: id) }
  }
}
