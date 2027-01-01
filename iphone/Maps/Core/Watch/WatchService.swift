import WatchConnectivity

/// The switch "Show on watch": the start of a navigation on foot or by bicycle counts as the user's send. As WearBridge
/// on Android.
struct WatchNavigationSwitch {
  /// Once in a navigation: neither a reroute nor the switch turned off and on is another start.
  private var isSent = false

  /// Whether the navigation that runs is sent now: as it starts, as its route comes or as the switch is turned on.
  mutating func sends(isOn: Bool, isNavigating: Bool, hasRoute: @autoclosure () -> Bool) -> Bool {
    guard isNavigating else {
      isSent = false
      return false
    }
    guard isOn, !isSent, hasRoute() else { return false }
    isSent = true
    return true
  }
}

/// The phone end of the watch link: shares the route and navigation, and sends maps, bookmarks and
/// tracks when the watch asks. The protocol is in `iphone/Watch/Shared/WatchProtocol.swift`.
@objc(MWMWatchService)
final class WatchService: NSObject {
  @objc static let shared = WatchService()

  private enum Constants {
    static let detailsInterval: TimeInterval = 1
    /// Message replies must stay under 64 KB.
    static let maxReplyBytes = 60000
    static let transfersDirectory = "WatchTransfers"
  }

  private var session: WCSession?
  private var routeState = WatchRouteState()
  private var lastDetails: WatchNavigationDetails?
  private var lastDetailsDate = Date.distantPast
  /// Says the iPhone is here while a sent navigation runs, whatever its position does: the watch counts the iPhone as
  /// lost when nothing comes (`WatchProtocol.phoneLostAfter`).
  private var heartbeat: Timer?
  /// Says that what the user sent lasts (`WatchRouteState.seenAt`). It stands still while the app is suspended: a
  /// navigation renews it with its positions too.
  private var renewal: Timer?
  /// The navigation sent to the watch in its Smart Stack; nil where there is none.
  private var activity: WatchNavigationActivityRule?

  @objc func start() {
    guard session == nil, WCSession.isSupported() else { return }
    startActivity()
    let session = WCSession.default
    session.delegate = self
    session.activate()
    self.session = session
    RoutingManager.routingManager.add(self)
  }

  /// A watch with the app is paired.
  @objc var canSendToWatch: Bool {
    canSend
  }

  /// Sends the bookmarks and tracks of the list to the watch: at once when the watch app is open,
  /// otherwise when it opens next. Returns false if there is no watch or the list is not found.
  @discardableResult
  func send(category id: UInt64) -> Bool {
    guard canSend, let session,
          let category = WatchDataSource.bookmarkCategories().first(where: { $0.categoryId == id })
    else { return false }
    let bookmarks = Self.bookmarks(category)
    do {
      let message = try WatchProtocol.message(.pushBookmarks, bookmarks)
      guard let data = message[WatchProtocol.Key.payload] as? Data, data.count <= Constants.maxReplyBytes else {
        try transfer(bookmarks)
        return true
      }
      if session.isReachable {
        session.sendMessage(message, replyHandler: nil) { _ in session.transferUserInfo(message) }
      } else {
        session.transferUserInfo(message)
      }
      return true
    } catch {
      LOG(.error, "Bookmarks are not sent to the watch: \(error)")
      return false
    }
  }

  private var canSend: Bool {
    guard let session, session.activationState == .activated else { return false }
    return session.isPaired && session.isWatchAppInstalled
  }

  // MARK: - Route

  /// The route was closed: the routing manager's listeners are not told about it.
  @objc func routeDidClose() {
    updateRoute(polylineChanged: true)
  }

  /// A navigation began, or goes on along an edited route.
  @objc func navigationDidStart() {
    updateRoute(polylineChanged: false)
  }

  /// Turned on during a navigation the switch sends that one; turned off, what is sent stays till its end.
  func showOnWatchDidChange() {
    updateRoute(polylineChanged: false)
  }

  /// What the user sent with "Send to Apple Watch", by the time of the send. The route goes to the watch only then
  /// (the owner's decision B3), and its navigation once started, until the route is closed on the iPhone; reroutes
  /// keep it, the next route needs a new send. The watch names it in its stop.
  private var sentId: Int64?
  /// What is sent came by the switch: it ends with its navigation, as planning sends nothing.
  private var isSentAutomatic = false
  private var navigationSwitch = WatchNavigationSwitch()

  /// "Send to Apple Watch" is offered: a watch with the app, and a route on foot or by bicycle.
  @objc var canSendRoute: Bool {
    canSend && Self.isForWatch(RoutingManager.routingManager.type)
  }

  /// The watch takes routes on foot and by bicycle only; the others are the iPhone's alone.
  private static func isForWatch(_ type: MWMRouterType) -> Bool {
    WatchRouterType(rawValue: Int(type.rawValue))?.isForWatch == true
  }

  /// Where the route goes, as its panel names it; none for a point without a name, nor for the user's own position.
  private static func destination() -> String? {
    guard let finish = MWMRouter.finishPoint(), !finish.isMyPosition, !finish.title.isEmpty else { return nil }
    return finish.title
  }

  /// "Send to Apple Watch" in the route preview; false without a built route on foot or by bicycle or a watch with the
  /// app.
  @objc func sendRoute() -> Bool {
    guard canSendRoute, RoutingManager.routingManager.isRoutingActive, WatchDataSource.routePolyline() != nil else {
      return false
    }
    newSend(isAutomatic: false)
    updateRoute(polylineChanged: true)
    return true
  }

  private func newSend(isAutomatic: Bool) {
    sentId = Int64(Date().timeIntervalSince1970 * 1000)
    isSentAutomatic = isAutomatic
  }

  /// The start of a navigation is a send with the switch on; true when it was sent now.
  private func sendBySwitch() -> Bool {
    let routing = RoutingManager.routingManager
    // Its points edited, the navigation goes on once the route is built.
    let isNavigating = routing.isOnRoute || MWMRouter.isResumingNavigation()
    if isSentAutomatic, !isNavigating {
      sentId = nil
    }
    let isSent = navigationSwitch.sends(isOn: Settings.showOnWatchEnabled(), isNavigating: isNavigating,
                                        hasRoute: routing.isOnRoute && Self.isForWatch(routing.type) &&
                                          WatchDataSource.routePolyline() != nil)
    if isSent {
      newSend(isAutomatic: true)
    }
    return isSent
  }

  /// Forced, it is sent even when unchanged: the watch may keep a route of an earlier run of the app. Unsent, the
  /// watch is told there is nothing.
  private func updateRoute(polylineChanged: Bool, force: Bool = false) {
    let polylineChanged = sendBySwitch() || polylineChanged
    let routing = RoutingManager.routingManager
    // Closed, or another way of travel than the watch takes chosen after the send: the send ends, so that neither the
    // route nor its guidance goes out; the next route needs a new send. With its points still there it is only planned
    // again, as from walking to cycling: its send stays, without a line until the new one.
    let isRouteOpen = routing.isRoutingActive || MWMRouter.pointsCount() > 0
    if !isRouteOpen || !Self.isForWatch(routing.type) {
      sentId = nil
    }
    var state = routeState
    if sentId == nil {
      state = WatchRouteState()
    } else if polylineChanged || !routing.isRoutingActive {
      state.polyline = WatchDataSource.routePolyline().map { WatchPolyline(coordinates: $0) }
      state.routerType = WatchRouterType(rawValue: Int(routing.type.rawValue))
      state.destination = Self.destination()
    }
    if sentId == nil {
      isSentAutomatic = false
    }
    state.navigationId = sentId
    state.isAutomatic = isSentAutomatic ? true : nil
    state.phoneLink = sentId == nil ? nil : WatchProtocol.phoneLinkVersion
    state.isNavigating = state.polyline != nil && routing.isOnRoute
    let details = state.isNavigating ? routing.routeInfo.map(Self.details) : nil
    state.details = details

    var routeChanged = state.polyline != routeState.polyline || state.isNavigating != routeState.isNavigating ||
      state.navigationId != routeState.navigationId || state.destination != routeState.destination
    // The context keeps the last details for a watch that opens the app later, but not every second.
    routeChanged = routeChanged || (state.details == nil) != (routeState.details == nil)
    routeChanged = routeChanged || isRenewalDue
    routeState = state
    if routeChanged || force {
      sendRouteState()
    }
    updateHeartbeat()
    updateActivity()
    if let details {
      sendDetails(details)
    }
  }

  private var isRenewalDue: Bool {
    guard sentId != nil, let seenAt = routeState.seenAt else { return false }
    return Date().timeIntervalSince1970 - Double(seenAt) / 1000 >= WatchProtocol.sendRenewInterval
  }

  private func sendRouteState() {
    renewal?.invalidate()
    renewal = nil
    if sentId != nil {
      routeState.seenAt = Int64(Date().timeIntervalSince1970 * 1000)
      let interval = WatchProtocol.sendRenewInterval
      renewal = Timer.scheduledTimer(withTimeInterval: interval, repeats: false) { [weak self] _ in
        self?.sendRouteState()
      }
    }
    guard canSend, let session else { return }
    do {
      try session.updateApplicationContext(WatchProtocol.message(.routeState, routeState))
    } catch {
      LOG(.warning, "Watch route state is not sent: \(error)")
    }
  }

  private func updateHeartbeat() {
    guard routeState.isNavigating else {
      heartbeat?.invalidate()
      heartbeat = nil
      return
    }
    guard heartbeat == nil else { return }
    heartbeat = Timer.scheduledTimer(withTimeInterval: WatchProtocol.aliveInterval, repeats: true) { [weak self] _ in
      self?.updateActivity()
      guard let self, canSend, let session, session.isReachable,
            let message = try? WatchProtocol.message(.alive, [String]()) else { return }
      session.sendMessage(message, replyHandler: nil)
    }
  }

  private func startActivity() {
    guard #available(iOS 18.0, *), !ProcessInfo.processInfo.isiOSAppOnMac else { return }
    activity = WatchNavigationActivityRule(activity: WatchNavigationLiveActivity(),
                                           turnName: { WatchDataSource.text(turn: $0.rawValue, roundaboutExit: $1 ?? 0) })
    NotificationCenter.default.addObserver(forName: UIApplication.willTerminateNotification, object: nil,
                                           queue: .main) { [weak self] _ in self?.activity?.end() }
  }

  /// With every position, and with the heartbeat while there is none.
  private func updateActivity() {
    guard let activity else { return }
    let isNavigating = RoutingManager.routingManager.isOnRoute || MWMRouter.isResumingNavigation()
    let state = UIApplication.shared.applicationState
    activity.update(.init(sendId: canSend && isNavigating ? sentId : nil,
                          details: routeState.details,
                          isBicycle: routeState.routerType == .bicycle,
                          isPhoneAppInFront: state == .active,
                          isPhoneAppBehind: state == .background,
                          isWatchAppInFront: session?.isReachable == true))
  }

  /// Hidden on the watch, or gone on with by the watch itself: the navigation stays here, its Live Activity goes.
  private func hideActivity(_ message: [String: Any]) {
    guard let id = WatchProtocol.payload([Int64].self, of: message)?.first else { return }
    activity?.hide(id)
    updateActivity()
  }

  private func sendDetails(_ details: WatchNavigationDetails) {
    guard canSend, let session, session.isReachable else { return }
    let now = Date()
    guard details != lastDetails, now.timeIntervalSince(lastDetailsDate) >= Constants.detailsInterval else { return }
    lastDetails = details
    lastDetailsDate = now
    guard let message = try? WatchProtocol.message(.navigationDetails, details) else { return }
    session.sendMessage(message, replyHandler: nil)
  }

  private static func details(_ info: RouteInfo) -> WatchNavigationDetails {
    WatchNavigationDetails(turn: WatchTurn(rawValue: info.turnDirection.rawValue) ?? .none,
                           roundaboutExit: info.roundExitNumber > 0 ? info.roundExitNumber : nil,
                           distanceToTurn: distance(info.distanceToTurn, info.turnUnits),
                           nextStreet: info.streetName.isEmpty ? nil : info.streetName,
                           remainingDistance: distance(info.targetDistance, info.targetUnits),
                           remainingTimeSeconds: Int(info.timeToTarget))
  }

  private static func distance(_ value: Double, _ unit: UnitLength) -> WatchDistance {
    switch unit {
    case .kilometers: WatchDistance(value: value, unit: .kilometers)
    case .feet: WatchDistance(value: value, unit: .feet)
    case .miles: WatchDistance(value: value, unit: .miles)
    default: WatchDistance(value: value, unit: .meters)
    }
  }

  // MARK: - Requests from the watch

  private func handle(_ kind: WatchProtocol.Kind, _ message: [String: Any]) throws -> [String: Any] {
    switch kind {
    case .listMaps:
      let maps = WatchDataSource.mapFiles().map {
        WatchPhoneMap(id: $0.mapId, name: $0.name, sizeBytes: $0.sizeBytes, version: $0.version)
      }
      return try WatchProtocol.message(.listMaps, maps)
    case .sendMaps:
      let ids = Set(WatchProtocol.payload([String].self, of: message) ?? [])
      for file in WatchDataSource.mapFiles() where ids.contains(file.mapId) {
        transfer(URL(fileURLWithPath: file.path), kind: .map, name: file.mapId)
      }
      return [:]
    case .listBookmarkCategories:
      let categories = WatchDataSource.bookmarkCategories().map {
        WatchBookmarkCategory(id: $0.categoryId, name: $0.name, bookmarksCount: $0.bookmarksCount,
                              tracksCount: $0.tracksCount)
      }
      return try WatchProtocol.message(.listBookmarkCategories, categories)
    case .sendBookmarkCategory:
      guard let id = WatchProtocol.payload([UInt64].self, of: message)?.first,
            let category = WatchDataSource.bookmarkCategories().first(where: { $0.categoryId == id })
      else { return [:] }
      let bookmarks = Self.bookmarks(category)
      let reply = try WatchProtocol.message(.sendBookmarkCategory, bookmarks)
      if let data = reply[WatchProtocol.Key.payload] as? Data, data.count <= Constants.maxReplyBytes {
        return reply
      }
      try transfer(bookmarks)
      return [:]
    case .stopNavigation:
      // "Stop on iPhone" on the watch, for the navigation it names and in time; planning is not the watch's to end.
      let payload = WatchProtocol.payload([Int64].self, of: message)
      guard let stop = payload.flatMap({ WatchProtocol.StopRequest(payload: $0) }), stop.isInTime(now: Date()) else {
        return [WatchProtocol.Key.error: "The stop came too late"]
      }
      if stop.navigationId == routeState.navigationId, RoutingManager.routingManager.isOnRoute {
        MWMNavigationDashboardManager.shared().stopRoutingButtonDidTap()
      }
      return [:]
    case .hideNavigation:
      hideActivity(message)
      return [:]
    case .routeState, .navigationDetails, .pushBookmarks, .mapTransferFailed, .alive:
      return [:]
    }
  }

  private static func bookmarks(_ category: WatchBookmarkCategoryInfo) -> WatchBookmarks {
    let bookmarks = WatchDataSource.bookmarks(inCategory: category.categoryId).map {
      WatchBookmarks.Bookmark(name: $0.name, latitude: $0.latitude, longitude: $0.longitude, color: $0.argb)
    }
    let tracks = WatchDataSource.tracks(inCategory: category.categoryId).map {
      WatchBookmarks.Track(name: $0.name, color: $0.argb, parts: $0.parts.map { WatchPolyline(coordinates: $0) })
    }
    return WatchBookmarks(categoryId: category.categoryId, name: category.name, bookmarks: bookmarks, tracks: tracks)
  }

  /// Lists too big for a message reply go as a file.
  private func transfer(_ bookmarks: WatchBookmarks) throws {
    let data = try WatchProtocol.encode(bookmarks)
    let directory = FileManager.default.temporaryDirectory.appendingPathComponent(Constants.transfersDirectory)
    try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
    let url = directory.appendingPathComponent("\(bookmarks.categoryId)-\(UUID().uuidString).plist")
    try data.write(to: url)
    transfer(url, kind: .bookmarks, name: String(bookmarks.categoryId))
  }

  private func transfer(_ url: URL, kind: WatchProtocol.FileKind, name: String) {
    guard canSend, let session else { return }
    let metadata = [WatchProtocol.FileKey.kind: kind.rawValue, WatchProtocol.FileKey.name: name]
    let pending = session.outstandingFileTransfers.contains {
      $0.file.metadata?[WatchProtocol.FileKey.name] as? String == name &&
        $0.file.metadata?[WatchProtocol.FileKey.kind] as? String == kind.rawValue
    }
    guard !pending else { return }
    session.transferFile(url, metadata: metadata)
  }
}

// MARK: - RoutingManagerListener

extension WatchService: RoutingManagerListener {
  func processRouteBuilderEvent(with code: RouterResultCode, countries _: [String]) {
    if code == .noError || code == .hasWarnings {
      updateRoute(polylineChanged: true)
    }
  }

  func didLocationUpdate() {
    updateRoute(polylineChanged: false)
  }

  func updateCameraInfo(isCameraOnRoute _: Bool, speedLimitMps _: Double) {}
}

// MARK: - WCSessionDelegate

extension WatchService: WCSessionDelegate {
  func session(_: WCSession, activationDidCompleteWith state: WCSessionActivationState, error: Error?) {
    if let error {
      LOG(.warning, "Watch session is not activated: \(error)")
    }
    guard state == .activated else { return }
    DispatchQueue.main.async { self.updateRoute(polylineChanged: true, force: true) }
  }

  func sessionDidBecomeInactive(_: WCSession) {}

  func sessionDidDeactivate(_ session: WCSession) {
    // The user switched to another watch.
    session.activate()
  }

  func sessionWatchStateDidChange(_: WCSession) {
    DispatchQueue.main.async { self.updateRoute(polylineChanged: true, force: true) }
  }

  func session(_: WCSession, didReceiveMessage message: [String: Any],
               replyHandler: @escaping ([String: Any]) -> Void) {
    DispatchQueue.main.async {
      guard let kind = WatchProtocol.kind(of: message) else {
        replyHandler([WatchProtocol.Key.error: "unsupported"])
        return
      }
      do {
        try replyHandler(self.handle(kind, message))
      } catch {
        LOG(.error, "Watch request \(kind.rawValue) failed: \(error)")
        replyHandler([WatchProtocol.Key.error: error.localizedDescription])
      }
    }
  }

  /// What the watch could not tell at once.
  func session(_: WCSession, didReceiveUserInfo userInfo: [String: Any]) {
    guard WatchProtocol.kind(of: userInfo) == .hideNavigation else { return }
    DispatchQueue.main.async { self.hideActivity(userInfo) }
  }

  func session(_ session: WCSession, didFinish fileTransfer: WCSessionFileTransfer, error: Error?) {
    if let error {
      LOG(.warning, "Watch file transfer failed: \(error)")
      // The watch learns of it only from here: it tells that the map did not come, queued until it can hear it.
      let metadata = fileTransfer.file.metadata ?? [:]
      if metadata[WatchProtocol.FileKey.kind] as? String == WatchProtocol.FileKind.map.rawValue,
         let name = metadata[WatchProtocol.FileKey.name] as? String,
         let message = try? WatchProtocol.message(.mapTransferFailed, [name]) {
        session.transferUserInfo(message)
      }
    }
    let url = fileTransfer.file.fileURL
    if url.path.contains("/\(Constants.transfersDirectory)/") {
      try? FileManager.default.removeItem(at: url)
    }
  }
}
