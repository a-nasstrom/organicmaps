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
    // Counted from the app coming to the front: behind, nothing comes and the phone is not lost for it.
    NotificationCenter.default.addObserver(forName: WKApplication.didBecomeActiveNotification, object: nil,
                                           queue: .main) { [weak self] _ in
      MainActor.assumeIsolated { self?.heard() }
    }
  }

  /// The phone navigates what it sent, but nothing came from it for `WatchProtocol.phoneLostAfter` since the app came
  /// to the front: out of reach, or without its position. The watch offers to go on by itself; anything from the
  /// phone ends it.
  @Published private(set) var isPhoneLost = false
  /// The user answered the lost phone's question: not asked again until the phone is back and lost anew.
  @Published private(set) var isLostAnswered = false
  private var lostTimer: Timer?

  var asksAboutLostPhone: Bool {
    isPhoneLost && !isLostAnswered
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
        guard let self, self.routeState.isNavigating else { return }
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

  func sendMaps(_ ids: [String]) async throws {
    _ = try await send(.sendMaps, payload: ids)
  }

  /// The phone ends this navigation; throws when it cannot be reached within `WatchProtocol.stopMaxAge`, after which
  /// the phone drops the stop too.
  func stopNavigation(_ id: Int64) async throws {
    let stop = WatchProtocol.StopRequest(navigationId: id, sentAt: Date())
    _ = try await send(.stopNavigation, payload: stop.payload, timeout: WatchProtocol.stopMaxAge)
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
    let state = received.navigationId == nil || isOtherKind ? WatchRouteState() : received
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
          self.heard()
        }
      }
    case .pushBookmarks:
      receiveBookmarks(message)
    default:
      break
    }
  }

  nonisolated func session(_: WCSession, didReceiveUserInfo userInfo: [String: Any]) {
    if WatchProtocol.kind(of: userInfo) == .pushBookmarks {
      receiveBookmarks(userInfo)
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
        return
      }
      Task { @MainActor in self.onMapReceived?(url, name) }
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
