import Foundation
import os
import WatchConnectivity
import WatchKit

/// The watch end of the phone link: receives the route, navigation details and files, and asks the
/// phone for maps, bookmarks and tracks. The protocol is in `Shared/WatchProtocol.swift`.
@MainActor
final class PhoneLink: NSObject, ObservableObject {
  enum LinkError: Error {
    case unreachable
    case badReply
    case timeout
  }

  private static let replyTimeout: TimeInterval = 15

  @Published private(set) var routeState = WatchRouteState()
  @Published private(set) var details: WatchNavigationDetails?
  @Published private(set) var isReachable = false

  /// A received map file, already moved out of the WatchConnectivity inbox.
  var onMapReceived: ((URL, String) -> Void)?
  var onBookmarksReceived: ((WatchBookmarks) -> Void)?

  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "phone")
  private let session: WCSession? = WCSession.isSupported() ? .default : nil
  /// The system woke the app for what the phone sent in the background (its route state): done once nothing more
  /// is pending. When it wakes the app is the system's choice: it may wait to spare the battery.
  private var connectivityTasks: [WKWatchConnectivityRefreshBackgroundTask] = []

  /// Received map files wait here until the map registers them.
  nonisolated static let incomingDirectory = FileManager.default.temporaryDirectory
    .appendingPathComponent("Incoming", isDirectory: true)

  func start() {
    guard let session else { return }
    session.delegate = self
    session.activate()
    // Counted from the app coming to the front: behind, nothing comes and the phone is not lost for it; the count
    // stops as the app leaves the front, so none is overdue on waking.
    NotificationCenter.default.addObserver(forName: WKApplication.didBecomeActiveNotification, object: nil,
                                           queue: .main) { [weak self] _ in
      MainActor.assumeIsolated {
        self?.dropForgottenRoute()
        self?.heard()
      }
    }
    NotificationCenter.default.addObserver(forName: WKApplication.willResignActiveNotification, object: nil,
                                           queue: .main) { [weak self] _ in
      MainActor.assumeIsolated {
        self?.lostTimer?.invalidate()
        self?.isPhoneLost = false
      }
    }
  }

  /// The phone navigates what it sent, but nothing came from it for `WatchProtocol.phoneLostAfter` since the app came
  /// to the front: out of reach. Its `alive` comes every 2 s also without a position; an older iPhone, which sends
  /// none (no `phoneLink`), is never judged so. The watch offers to go on by itself; anything from the phone ends it.
  @Published private(set) var isPhoneLost = false
  /// The user answered the lost phone's question: not asked again until the phone is back and lost anew.
  @Published private(set) var isLostAnswered = false
  private var lostTimer: Timer?

  var asksAboutLostPhone: Bool {
    isPhoneLost && !isLostAnswered
  }

  /// What the iPhone sent is asked about (full run P2): only a send within `WatchProtocol.sendAskedAge`, judged as it
  /// comes and again as the app comes to the front. An older one, read as the app opens late, is shown when the watch
  /// is free and stays in the menu, never asked about: the newest state wins.
  var asksAboutSend: Bool {
    WatchProtocol.isRecentSend(routeState.navigationId, now: Date())
  }

  /// The iPhone's last packet of the navigation it sent; its state's own time may be older.
  private var lastPacket = Date.distantPast

  private func sentRoute(_ state: WatchRouteState) -> WatchProtocol.SentRoute {
    let packet = state.navigationId == routeState.navigationId ? lastPacket.timeIntervalSince1970 * 1000 : 0
    return WatchProtocol.sentRoute(seenAt: max(state.seenAt ?? state.navigationId ?? 0, Int64(packet)), now: Date())
  }

  /// What the iPhone sent is its state now (`WatchProtocol.sentRoute`). After an hour of silence it is not shown by
  /// itself: it stays in the menu, and on the map if it is there already, as the iPhone may have died on the way.
  var isSendCurrent: Bool {
    sentRoute(routeState) == .current
  }

  /// Kept from an earlier time in front, its iPhone silent since: gone.
  private func dropForgottenRoute() {
    if routeState.navigationId != nil, sentRoute(routeState) == .gone {
      routeState = WatchRouteState()
      details = nil
    }
  }

  /// A packet of its navigation: what it sent is its state now.
  private func heardNow() {
    lastPacket = Date()
    heard()
  }

  /// The iPhone could not be reached to stop its navigation: told only while the app is in front and the iPhone still
  /// navigates what the watch asked to stop; an answer that comes while the app is away is not told.
  func tellsStopUnreachable(_ id: Int64) -> Bool {
    WKApplication.shared().applicationState == .active && routeState.navigationId == id
  }

  /// Where the iPhone's route goes and how long it is, for its question.
  var sentRouteSummary: String {
    routeState.summary { WatchDistance(value: $0, unit: .meters).formatted } ?? ""
  }

  /// The iPhone navigates and ends it on the watch's word; an older iPhone app does not.
  var canStopOnPhone: Bool {
    routeState.isNavigating && routeState.navigationId != nil
  }

  func answerLostPhone() {
    isLostAnswered = true
  }

  /// Anything from the phone: it is back, and the time to count it lost starts again.
  private func heard() {
    isPhoneLost = false
    isLostAnswered = false
    lostTimer?.invalidate()
    lostTimer = Timer.scheduledTimer(withTimeInterval: WatchProtocol.phoneLostAfter, repeats: false) { [weak self] _ in
      MainActor.assumeIsolated {
        guard let self, self.routeState.isNavigating,
              (self.routeState.phoneLink ?? 1) >= WatchProtocol.phoneLinkVersion,
              WKApplication.shared().applicationState == .active else { return }
        self.isPhoneLost = true
      }
    }
  }

  func handle(_ task: WKWatchConnectivityRefreshBackgroundTask) {
    connectivityTasks.append(task)
    completeConnectivityTasks()
    // Never held past the system's patience, should the session not settle.
    let maxSeconds = 15.0
    DispatchQueue.main.asyncAfter(deadline: .now() + maxSeconds) { [weak self] in self?.finishConnectivityTasks() }
  }

  /// A moment after a delivery, so that what it started (a notification) is handed to the system first.
  func completeConnectivityTasks() {
    guard !connectivityTasks.isEmpty else { return }
    Task { @MainActor in
      try? await Task.sleep(for: .seconds(1))
      guard let session, session.activationState == .activated, !session.hasContentPending else { return }
      finishConnectivityTasks()
    }
  }

  private func finishConnectivityTasks() {
    connectivityTasks.forEach { $0.setTaskCompletedWithSnapshot(false) }
    connectivityTasks.removeAll()
  }

  func listMaps() async throws -> [WatchPhoneMap] {
    try await request(.listMaps, payload: [String](), reply: [WatchPhoneMap].self)
  }

  /// Why a map asked from the iPhone did not come: the iPhone out of reach, no room on the watch (with the bytes to
  /// free, as the core counts them for a download), or the transfer broken off; told as the downloads tell their
  /// causes. As PhoneMapFailure on Wear OS.
  struct MapFailure: Equatable {
    enum Cause {
      case phoneAway
      case noSpace
      case interrupted
    }

    let cause: Cause
    var missingBytes: Int64 = 0

    var text: String {
      switch cause {
      case .phoneAway: L("watch_iphone_not_connected")
      case .noSpace: MapDownloader.Failure(reason: .noSpace, missingBytes: missingBytes).text
      case .interrupted: MapDownloader.Failure(reason: .interrupted, missingBytes: 0).text
      }
    }
  }

  /// The maps asked for that did not come, and why; asked again, the cause goes.
  @Published private(set) var mapFailures: [String: MapFailure] = [:]

  /// Maps that do not fit on the watch are not asked for: they fail at once with the bytes to free.
  func refusesForSpace(_ maps: [WatchPhoneMap]) -> Bool {
    let missing = WatchMapsCatalog.missingBytes(maps.reduce(0) { $0 + $1.sizeBytes }, free: MapDownloader.freeBytes)
    guard missing > 0 else { return false }
    for map in maps {
      mapFailures[map.id] = MapFailure(cause: .noSpace, missingBytes: missing)
    }
    return true
  }

  func sendMaps(_ ids: [String]) async throws {
    for id in ids {
      mapFailures[id] = nil
    }
    do {
      _ = try await send(.sendMaps, payload: ids)
    } catch {
      for id in ids {
        mapFailures[id] = MapFailure(cause: .phoneAway)
      }
      throw error
    }
  }

  /// The phone ends this navigation; throws when it cannot be reached within `WatchProtocol.stopWait`. The phone drops
  /// a stop older than the shorter `stopAcceptAge`.
  func stopNavigation(_ id: Int64) async throws {
    let stop = WatchProtocol.StopRequest(navigationId: id, sentAt: Date())
    _ = try await send(.stopNavigation, payload: stop.payload, timeout: WatchProtocol.stopWait)
  }

  /// The user hid this navigation on the watch, or the watch goes on with it by itself: the phone's Live Activity goes.
  /// Out of reach, the phone is told once it is back.
  func tellHidden(_ id: Int64) {
    Task {
      do {
        _ = try await send(.hideNavigation, payload: [id])
      } catch LinkError.badReply {
        // An older iPhone: it has no Live Activity to take away.
      } catch {
        guard let session, session.activationState == .activated,
              let message = try? WatchProtocol.message(.hideNavigation, [id]) else { return }
        session.transferUserInfo(message)
      }
    }
  }

  func listBookmarkCategories() async throws -> [WatchBookmarkCategory] {
    try await request(.listBookmarkCategories, payload: [String](), reply: [WatchBookmarkCategory].self)
  }

  /// The list, or nil when the phone transfers it as a file because it is big.
  func sendBookmarkCategory(_ id: UInt64) async throws -> WatchBookmarks? {
    try await WatchProtocol.payload(WatchBookmarks.self, of: send(.sendBookmarkCategory, payload: [id]))
  }

  private func request<T: Decodable>(_ kind: WatchProtocol.Kind, payload: some Encodable,
                                     reply _: T.Type) async throws -> T {
    let reply = try await send(kind, payload: payload)
    guard let value = WatchProtocol.payload(T.self, of: reply) else { throw LinkError.badReply }
    return value
  }

  private func send(_ kind: WatchProtocol.Kind, payload: some Encodable,
                    timeout: TimeInterval = replyTimeout) async throws -> [String: Any] {
    guard let session, session.activationState == .activated, session.isReachable else {
      logger.warning("Phone is not reachable for \(kind.rawValue)")
      throw LinkError.unreachable
    }
    let message = try WatchProtocol.message(kind, payload)
    let reply: [String: Any] = try await withCheckedThrowingContinuation { continuation in
      // The phone may never answer; whichever comes first resumes.
      let once = ResumeOnce(continuation)
      session.sendMessage(message, replyHandler: { once.resume(.success($0)) },
                          errorHandler: { once.resume(.failure($0)) })
      DispatchQueue.main.asyncAfter(deadline: .now() + timeout) {
        once.resume(.failure(LinkError.timeout))
      }
    }
    if let error = reply[WatchProtocol.Key.error] as? String {
      logger.warning("Phone failed \(kind.rawValue): \(error)")
      throw LinkError.badReply
    }
    return reply
  }

  private func apply(context: [String: Any]) {
    guard WatchProtocol.kind(of: context) == .routeState,
          let received = WatchProtocol.payload(WatchRouteState.self, of: context) else { return }
    // Only what the user sent from the iPhone (the owner's decision B3): an older iPhone app, which sends its route
    // without that, counts as nothing, and so does a route by car or public transport it still sends (C10).
    let isOtherKind = received.polyline != nil && received.routeType == nil
    // Its iPhone silent for too long: the same.
    let isGone = sentRoute(received) == .gone
    let state = received.navigationId == nil || isOtherKind || isGone ? WatchRouteState() : received
    if state.navigationId != routeState.navigationId {
      lastPacket = .distantPast
    }
    routeState = state
    details = state.isNavigating ? state.details : nil
    heard()
  }

  private func updateReachability() {
    isReachable = session?.isReachable ?? false
  }
}

extension PhoneLink: WCSessionDelegate {
  nonisolated func session(_ session: WCSession, activationDidCompleteWith _: WCSessionActivationState,
                           error: Error?) {
    let context = session.receivedApplicationContext
    Task { @MainActor in
      if let error {
        self.logger.warning("Session is not activated: \(error.localizedDescription)")
      }
      self.apply(context: context)
      self.updateReachability()
      self.completeConnectivityTasks()
    }
  }

  nonisolated func sessionReachabilityDidChange(_: WCSession) {
    Task { @MainActor in self.updateReachability() }
  }

  nonisolated func session(_: WCSession, didReceiveApplicationContext context: [String: Any]) {
    Task { @MainActor in
      self.apply(context: context)
      self.completeConnectivityTasks()
    }
  }

  nonisolated func session(_: WCSession, didReceiveMessage message: [String: Any]) {
    switch WatchProtocol.kind(of: message) {
    case .navigationDetails:
      guard let details = WatchProtocol.payload(WatchNavigationDetails.self, of: message) else { return }
      Task { @MainActor in
        if self.routeState.isNavigating {
          self.details = details
          self.heardNow()
        }
      }
    case .pushBookmarks:
      receiveBookmarks(message)
    case .alive:
      Task { @MainActor in
        if self.routeState.isNavigating {
          self.heardNow()
        }
      }
    default:
      break
    }
  }

  nonisolated func session(_: WCSession, didReceiveUserInfo userInfo: [String: Any]) {
    switch WatchProtocol.kind(of: userInfo) {
    case .pushBookmarks:
      receiveBookmarks(userInfo)
    case .mapTransferFailed:
      let ids = WatchProtocol.payload([String].self, of: userInfo) ?? []
      Task { @MainActor in
        for id in ids {
          self.mapFailures[id] = MapFailure(cause: .interrupted)
        }
      }
    default:
      break
    }
    Task { @MainActor in self.completeConnectivityTasks() }
  }

  private nonisolated func receiveBookmarks(_ message: [String: Any]) {
    guard let bookmarks = WatchProtocol.payload(WatchBookmarks.self, of: message) else { return }
    Task { @MainActor in self.onBookmarksReceived?(bookmarks) }
  }

  nonisolated func session(_: WCSession, didReceive file: WCSessionFile) {
    let metadata = file.metadata ?? [:]
    guard let kindValue = metadata[WatchProtocol.FileKey.kind] as? String,
          let kind = WatchProtocol.FileKind(rawValue: kindValue),
          let name = metadata[WatchProtocol.FileKey.name] as? String else { return }
    let logger = Logger(subsystem: "app.organicmaps.watch", category: "phone")
    switch kind {
    case .map:
      // The inbox file is deleted when this method returns.
      let directory = Self.incomingDirectory
      let url = directory.appendingPathComponent(name).appendingPathExtension("mwm")
      do {
        try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        try? FileManager.default.removeItem(at: url)
        try FileManager.default.moveItem(at: file.fileURL, to: url)
      } catch {
        logger.error("Cannot keep the received map \(name): \(error.localizedDescription)")
        Task { @MainActor in self.mapFailures[name] = MapFailure(cause: .interrupted) }
        return
      }
      Task { @MainActor in
        self.mapFailures[name] = nil
        self.onMapReceived?(url, name)
      }
    case .bookmarks:
      guard let data = try? Data(contentsOf: file.fileURL),
            let bookmarks = try? WatchProtocol.decode(WatchBookmarks.self, from: data) else {
        logger.error("Cannot read the received bookmarks \(name)")
        return
      }
      Task { @MainActor in self.onBookmarksReceived?(bookmarks) }
    }
  }
}

private final class ResumeOnce: @unchecked Sendable {
  private var continuation: CheckedContinuation<[String: Any], Error>?
  private let lock = NSLock()

  init(_ continuation: CheckedContinuation<[String: Any], Error>) {
    self.continuation = continuation
  }

  func resume(_ result: Result<[String: Any], Error>) {
    lock.lock()
    let continuation = continuation
    self.continuation = nil
    lock.unlock()
    continuation?.resume(with: result)
  }
}
