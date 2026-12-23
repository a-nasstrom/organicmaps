import simd
import SwiftUI
import WatchKit

func L(_ key: String) -> String {
  NSLocalizedString(key, comment: "")
}

struct RootScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var workout: WorkoutSession
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var model: MapModel
  @Environment(\.scenePhase) private var scenePhase
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  /// The first frame only sets up the crown. On watchOS 27.3 the first view that takes the crown makes the system's
  /// crown indicator window, whose status bar change lays out a navigation bar inside SwiftUI's update and stops the
  /// app; without a navigation stack yet, nothing is laid out, and the map's crown later finds the indicator made.
  @State private var hasCrownIndicator = false
  @State private var crownWarmUp = 0.0
  /// The rebuilds' give-up was told and closed.
  @State private var isRebuildFailureTold = false

  /// Once per give-up: a new one after a route is found again or Try Again is told again.
  private var isTellingRebuildFailure: Binding<Bool> {
    Binding(get: { navigator.couldNotRebuild && !isRebuildFailureTold && !isLuminanceReduced },
            set: { isShown in
              // Try Again has already cleared the give-up: the next one is told too.
              if !isShown, navigator.couldNotRebuild {
                isRebuildFailureTold = true
              }
            })
  }

  var body: some View {
    if hasCrownIndicator {
      screens
    } else {
      palette.panel
        .ignoresSafeArea()
        .focusable()
        .digitalCrownRotation($crownWarmUp)
        .task { hasCrownIndicator = true }
    }
  }

  private var screens: some View {
    NavigationStack(path: $app.path) {
      MapScreen()
        .navigationDestination(for: Screen.self) { screen in
          switch screen {
          case .menu: MenuScreen()
          case .maps: MapsScreen()
          case .phoneMaps: PhoneMapsScreen()
          case .bookmarks: BookmarksScreen()
          case .collection(let id): CollectionScreen(id: id)
          case .bookmark(let id, let index): BookmarkScreen(collectionId: id, index: index)
          case .track(let id, let index): TrackScreen(collectionId: id, index: index)
          case .trails: TrailsScreen()
          case .download(let id): DownloadScreen(parentId: id)
          case .trail(let index): TrailScreen(index: index)
          case .routeOverview: RouteOverviewScreen()
          case .navigationStats: NavigationStatsScreen()
          case .ahead: AheadScreen()
          case .navigations: NavigationsScreen()
          case .startWorkout: StartWorkoutScreen()
          case .navigation(let id): NavigationSummaryScreen(id: id)
          case .layers: LayersScreen()
          case .settings: SettingsScreen()
          case .routeOptions: RouteOptionsScreen()
          case .importTracks: PhoneBookmarksScreen()
          case .search: SearchScreen()
          case .loop: LoopScreen()
          case .searchResults(let query, let isCategory): SearchResultsScreen(query: query, isCategory: isCategory)
          }
        }
    }
    // Before the system's requests, whatever screen asked: the position at the first start, Health and the motion
    // when a workout needs them, one after the other.
    .sheet(isPresented: Binding(get: { workout.isAskingHealth }, set: {
      if !$0 {
        workout.answerHealth(allow: false)
      }
    })) {
      AccessNote(image: "heart.fill", color: palette.heart, title: L("watch_health_access_title"),
                 text: L("watch_health_access_text"), answer: workout.answerHealth)
    }
    // A workout the killed app left: only an answer ends the question, the workout paused until then.
    .sheet(isPresented: Binding(get: { navigator.recovered != nil }, set: { _ in })) {
      RecoveryNote(navigator: navigator) {
        // Kept by the user's choice: its summary does not ask again whether to keep a short one.
        app.isRecoverySaved = true
        navigator.saveRecovered()
        if navigator.arrival == nil {
          app.isRecoverySaved = false
        }
      }
    }
    .sheet(isPresented: Binding(get: { model.isAskingLocation }, set: {
      if !$0 {
        model.answerLocation(allow: false)
      }
    })) {
      AccessNote(image: "location.fill", color: palette.action, title: L("watch_location_access_title"),
                 text: L("watch_location_access_text"), answer: model.answerLocation)
    }
    .sheet(isPresented: $model.isTellingLocationOff) {
      AccessNote(image: "location.slash.fill", color: palette.accent, title: L("watch_location_off_title"),
                 text: L("watch_location_off_text")) { _ in model.isTellingLocationOff = false }
    }
    .onChange(of: navigator.phase == .navigating || navigator.activity != nil) { _, isActive in
      if isActive {
        model.tellLocationOffIfDenied()
      }
    }
    .sheet(isPresented: Binding(get: { model.isAskingMotion && !workout.isAskingHealth }, set: {
      if !$0 {
        model.answerMotion(allow: false)
      }
    })) {
      AccessNote(image: "figure.walk.motion", color: palette.good, title: L("watch_motion_access_title"),
                 text: L("watch_motion_access_text"), answer: model.answerMotion)
    }
    // The rebuilds gave up for now (wearable::RouteRebuild): told once over whatever screen is open, as on Wear OS;
    // the watch still tries as the user moves on.
    .alert(L(navigator.isNoMapToRebuild ? "watch_no_map_to_rebuild" : "watch_could_not_rebuild"),
           isPresented: isTellingRebuildFailure) {
      Button(L("try_again")) { navigator.retryRebuild() }
      Button(L("ok"), role: .cancel) {}
    }
    .onChange(of: navigator.couldNotRebuild) { _, couldNot in
      if !couldNot {
        isRebuildFailureTold = false
      }
    }
    // A route the user sent from the iPhone while the watch is busy, over whatever screen is open.
    .alert(L("watch_route_from_iphone"), isPresented: $app.isOfferingPhoneRoute) {
      Button(L("accept"), action: app.acceptPhoneRoute)
      Button(L("later"), role: .cancel, action: app.declinePhoneRoute)
    } message: {
      Text(app.phone.sentRouteSummary)
    }
    // The sensors and the frames follow what the user sees.
    .onChange(of: scenePhase, initial: true) {
      updateScreen()
      if scenePhase == .active {
        app.phoneRouteInView()
      }
    }
    .onChange(of: isLuminanceReduced) { updateScreen() }
    .onChange(of: app.path.isEmpty && app.placeDetails == nil, initial: true) { _, isShown in
      app.map.setMapShown(isShown)
    }
    // The planned route's map and overview left for another screen: its Go does not start behind it. A recovered or
    // handed over route waits on.
    .onChange(of: [nil, .routeOverview].contains(app.path.last) && app.placeDetails == nil) { _, isOnPlan in
      if !isOnPlan, navigator.isWaitingAfterGo {
        navigator.cancelWaitingForPosition()
      }
    }
  }

  private func updateScreen() {
    let isShown = scenePhase != .background
    app.map.setScreen(isVisible: isShown && !isLuminanceReduced, isAlwaysOn: isShown && isLuminanceReduced)
  }
}

struct MapScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession
  /// The wrist is down: the screen stays on dimmed while the navigation's workout runs (Always On).
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  /// The user's language's. The map and the panel are never mirrored: the core places the position beside a panel at
  /// the left. What is told over the map keeps this direction.
  @Environment(\.layoutDirection) private var layoutDirection
  @State private var lastDrag: CGSize = .zero
  /// The route of a recovered navigation could not be restored: told for a while.
  @State private var isTellingRouteNotRestored = false
  @StateObject private var press = LongPress()
  /// The crown zooms the map: it gets the focus from the first frame's view (RootScreen).
  @FocusState private var hasCrown: Bool

  /// A card over the bottom of the map: the place, a trail, a way or a map to download.
  private var showsBottomCard: Bool {
    (app.selection != nil && navigator.phase != .building)
      || (app.trailPreview != nil && navigator.phase == .idle)
      || (app.wayPreview != nil && navigator.phase == .idle && navigator.activity == nil)
      || (app.missingMap != nil && app.selection == nil)
  }

  /// The panel of the outing now, nil without one.
  private var sidePanel: WatchSidePanel? {
    WatchSidePanel.of(navigator: navigator, heartRate: workout.metrics.heartRate, phone: phone,
                      details: navigationDetails, isPhone: showsPhoneRoute)
  }

  /// The system mirrors the bars, not the map under them: the menu, over the panel, stays at the left.
  private var isRightToLeft: Bool {
    layoutDirection == .rightToLeft
  }

  /// The panel's part of the screen, in points.
  private static func width(of panel: WatchSidePanel?) -> CGFloat {
    (WKInterfaceDevice.current().screenBounds.width * (panel?.share ?? 0)).rounded()
  }

  var body: some View {
    let panel = sidePanel
    let panelWidth = Self.width(of: panel)
    GeometryReader { geometry in
      ZStack {
        // With the wrist down the map is not drawn (AlwaysOnScreen over it).
        if !isLuminanceReduced {
          MapLayerView(layer: model.layer, size: geometry.size, pin: app.pin)
        }
      }
      .frame(width: geometry.size.width, height: geometry.size.height)
      .contentShape(Rectangle())
      // A tap with the wrist down wakes the screen, it does not select or move.
      .allowsHitTesting(!isLuminanceReduced)
      .gesture(
        DragGesture(minimumDistance: 2)
          .onChanged { value in
            model.drag(by: CGSize(width: value.translation.width - lastDrag.width,
                                  height: value.translation.height - lastDrag.height))
            lastDrag = value.translation
          }
          .onEnded { _ in
            lastDrag = .zero
            model.endDrag()
          }
      )
      // A double tap toggles a close and an overview zoom (the crown zooms freely). A tap drops a pin on the point, the object only when right on it: any point
      // can be chosen. A long tap selects the nearest object or trail, as the phone's tap.
      .gesture(
        SpatialTapGesture(count: 2)
          .onEnded { value in model.doubleTap(at: value.location) }
          .exclusively(before: SpatialTapGesture().onEnded { value in
            // The release after a long tap is not a tap.
            guard !press.hasFired else { return }
            Task { await app.dropPin(atScreenPoint: value.location) }
          })
      )
      .simultaneousGesture(
        DragGesture(minimumDistance: 0)
          .onChanged { value in
            press.track(value) { location in Task { await app.select(atScreenPoint: location) } }
          }
          .onEnded { _ in press.end() }
      )
      .overlay {
        if let location = press.ringLocation {
          LongPressRing(progress: press.progress)
            .position(location)
        }
      }
      .focusable()
      .focused($hasCrown)
      .digitalCrownRotation($model.zoom, from: MWMWatchMap.minZoom, through: MWMWatchMap.maxZoom, by: 0.1,
                            sensitivity: .medium, isContinuous: false, isHapticFeedbackEnabled: true)
      .onAppear {
        model.setScreenSize(geometry.size)
        hasCrown = true
      }
      .onChange(of: geometry.size) { _, size in model.setScreenSize(size) }
    }
    .ignoresSafeArea()
    // A shade under the clock and the top buttons, as the watch's own map apps have: the time reads over
    // the light map too.
    .overlay(alignment: .top) {
      LinearGradient(colors: [palette.panel.opacity(model.isDarkMap ? 0.35 : 0.55), .clear], startPoint: .top,
                     endPoint: .bottom)
        .frame(height: 64)
        .ignoresSafeArea()
        .allowsHitTesting(false)
    }
    // The bars of the buttons at the top and the bottom, laid out by the system: what the safe area leaves out.
    .overlay {
      GeometryReader { geometry in
        let safe = geometry.frame(in: .global)
        Color.clear.preference(key: MapControlFrames.self, value: toolbarBands(safe: safe))
      }
      .allowsHitTesting(false)
    }
    .onChange(of: navigator.recoveredWithoutRoute, initial: true) { _, isWithout in
      guard isWithout, navigator.takeRecoveredWithoutRoute() else { return }
      isTellingRouteNotRestored = true
      Task {
        try? await Task.sleep(for: .seconds(WatchPosition.onceNoticeSeconds))
        isTellingRouteNotRestored = false
      }
    }
    // With the wrist down the map shows where the user is, as the phone comes back to the position.
    .onChange(of: isLuminanceReduced) { _, reduced in
      if reduced, navigator.phase == .navigating || navigator.activity != nil {
        model.showMyPosition()
      }
    }
    .overlay {
      // The card offers the map here; without it, where to get maps.
      if !model.hasMaps, app.missingMap == nil {
        NoMapsHint()
      }
    }
    .overlay {
      // The +/- buttons, a setting: placed by the core among the other controls (their frames are the screen's).
      if let frame = model.zoomButtonsFrame, !isLuminanceReduced {
        GeometryReader { geometry in
          let origin = geometry.frame(in: .global).origin
          VStack(spacing: 6) {
            zoomButton("plus", label: L("zoom_in"), action: model.zoomIn)
            zoomButton("minus", label: L("zoom_out"), action: model.zoomOut)
          }
          .position(x: frame.midX - origin.x, y: frame.midY - origin.y)
        }
      }
    }
    .overlay(alignment: .leading) {
      if let panel, !isLuminanceReduced {
        SidePanel(panel: panel, details: navigationDetails, width: panelWidth, isLowerCovered: isPanelLowerCovered,
                  hasCards: navigator.activity != nil, isMain: app.path.isEmpty && !isPanelLowerCovered,
                  onOpen: openFromPanel)
          .overMap()
          .ignoresSafeArea()
      }
    }
    // The position is in the middle of the map's part.
    .onChange(of: panel?.share ?? 0, initial: true) { _, share in
      model.panelWidth = share
    }
    .overlay(alignment: .top) {
      Group {
        let notice = WatchSidePanel.notice(waiting: waitingNotices.map { NSNumber(value: $0.rawValue) },
                                           turn: panel?.turn)
        if notice != .none {
          // One at a time, over the map's part.
          noticePanel(notice)
            .environment(\.layoutDirection, layoutDirection)
            .padding(.leading, panelWidth)
        } else if panel?.turn == nil {
          RoutePointHint()
            .environment(\.layoutDirection, layoutDirection)
        }
      }
      .overMap()
      // Below the top buttons and the clock: the safe area's top is under the bar of the buttons on every watch
      // (the Ultra's sits lower than a fixed offset).
      .padding(.horizontal, 4)
      .ignoresSafeArea(edges: [.horizontal, .bottom])
    }
    .environment(\.layoutDirection, .leftToRight)
    .overlay {
      if navigator.phase == .building {
        PlanningPanel()
      } else if navigator.phase == .preview, navigator.isWaitingForPosition, !isLuminanceReduced {
        PositionWaitPanel()
      }
    }
    .overlay(alignment: .bottom) {
      Group {
        if app.selection != nil, navigator.phase != .building {
          PlaceCard()
        } else if app.trailPreview != nil, navigator.phase == .idle {
          TrailPreviewCard()
        } else if app.wayPreview != nil, navigator.phase == .idle, navigator.activity == nil {
          WayPreviewCard()
        } else if let node = app.missingMap, app.selection == nil {
          MissingMapCard(node: node)
        }
      }
      .overMap()
      // Apart from the buttons under it.
      .padding(.horizontal, 6)
      .padding(.bottom, 6)
    }
    // Outside the overlays: a preference goes up only, and those of the panel and the card come from them.
    .onPreferenceChange(MapControlFrames.self) { frames in
      model.setControlFrames(isLuminanceReduced ? [] : frames)
    }
    .overlay {
      if isLuminanceReduced {
        AlwaysOnScreen(details: navigationDetails)
          .ignoresSafeArea()
      }
    }
    // A free workout back at its start, as the watches offer to end a loop there.
    .confirmationDialog(L("watch_back_at_start"), isPresented: $navigator.isOfferingEndAtStart,
                        titleVisibility: .visible) {
      Button(L("navigation_stop_button"), role: .destructive) { navigator.stop() }
      Button(L("cancel"), role: .cancel) {}
    }
    .sheet(item: $navigator.arrival, onDismiss: {
      navigator.recording = nil
      app.isRecoverySaved = false
    }) { summary in
      WorkoutSummaryScreen(summary: summary, onShowMap: { navigator.arrival = nil },
                           offersSaving: navigator.recording?.id == summary.id,
                           asksAboutShort: !app.isRecoverySaved)
    }
    .toolbar {
      // The menu and the position together at the top; with the panel no menu button, but its place is kept: without it
      // the system moves the clock from the middle to over the panel.
      ToolbarItem(placement: isRightToLeft ? .topBarTrailing : .topBarLeading) {
        if panel != nil {
          // It takes the taps over the panel's top.
          Color.clear
            .contentShape(Rectangle())
            .onTapGesture(perform: openFromPanel)
            .accessibilityHidden(true)
        } else if !isLuminanceReduced {
          Button {
            app.path.append(.menu)
          } label: {
            Image(systemName: "list.bullet")
          }
        }
      }
      ToolbarItem(placement: isRightToLeft ? .topBarLeading : .topBarTrailing) {
        if !isLuminanceReduced {
          locationButton
        }
      }
      // Only with something in it: an empty bar still takes the taps over its area, on the Ultra a large part of
      // the map's bottom (F17).
      if !isLuminanceReduced, let content = bottomBarContent {
        ToolbarItemGroup(placement: .bottomBar) {
          bottomBar(content)
        }
      }
    }
    .sheet(item: $app.placeDetails) { place in
      PlaceScreen(place: place)
    }
    // Instead of the route that needs them: the maps to download, the route built when they are there.
    .sheet(isPresented: Binding(get: { navigator.missingMaps?.blocksRoute == true },
                                set: {
                                  if !$0 {
                                    navigator.dismissMissingMaps()
                                  }
                                })) {
      MissingMapsScreen()
    }
    .alert(navigator.errorKey.map(L) ?? "", isPresented: isShowingError) {
      Button(L("ok")) {}
    }
    .alert(L("watch_iphone_not_reachable"), isPresented: $app.isPhoneStopUnreachable) {
      Button(L("ok")) {}
    }
  }

  /// What the bar at the bottom holds; nothing on the plain map, where no bar is laid out.
  private enum BottomBar {
    case place, building, preview, trail, way, phoneRoute
  }

  private var bottomBarContent: BottomBar? {
    switch navigator.phase {
    case _ where app.selection != nil && navigator.phase != .building: .place
    case .building: .building
    case .preview: .preview
    case .idle where app.trailPreview != nil: .trail
    case .idle where app.wayPreview != nil && navigator.activity == nil: .way
    case .idle where showsPhoneRouteButtons: .phoneRoute
    // The panel tells the outing.
    case .navigating, .idle: nil
    }
  }

  @ViewBuilder private func bottomBar(_ content: BottomBar) -> some View {
    switch content {
    case .place:
      PlaceButtons()
    case .building:
      ProgressView()
      Spacer()
      Button(role: .cancel, action: navigator.cancel) {
        Image(systemName: "xmark")
      }
    case .preview:
      RoutePreview()
    case .trail:
      TrailPreviewButtons()
    case .way:
      WayPreviewButtons()
    case .phoneRoute:
      let isBesidePanel = sidePanel != nil
      if isBesidePanel, !isRightToLeft {
        Spacer()
      }
      PhoneRouteButtons(isBesidePanel: isBesidePanel)
      if isBesidePanel, isRightToLeft {
        Spacer()
      }
    }
  }

  private func zoomButton(_ image: String, label: String, action: @escaping () -> Void) -> some View {
    Button(action: action) {
      Image(systemName: image)
        .font(.system(size: 17, weight: .semibold))
        .foregroundStyle(palette.primaryText)
        .frame(width: 32, height: 32)
        // Darker on the light map, outlined brighter on the dark one.
        .background(palette.panel.opacity(model.isDarkMap ? 0.5 : 0.65), in: Circle())
        .overlay(Circle().stroke(palette.primaryText.opacity(model.isDarkMap ? 0.35 : 0.2), lineWidth: 1))
    }
    .buttonStyle(.plain)
    // Not the symbol's name, which VoiceOver reads as "Add".
    .accessibilityLabel(label)
  }

  /// The outing's cards; the rest of the app is for after it (the owner's choice). The phone's route has none here: the
  /// menu.
  private func openFromPanel() {
    app.path.append(navigator.activity == nil ? .menu : .navigationStats)
  }

  /// "My position": back to the position, then a tap turns the map along the compass (along the way while
  /// navigating) and back north up. Its own sign, the position's arrow; while the map turns, a compass needle showing
  /// the north, as on Wear OS.
  private var locationButton: some View {
    Button(action: model.tapPositionButton) {
      if model.isFollowing, model.isMapTurned {
        CompassNeedle()
          .rotationEffect(.degrees(model.northOnScreen))
      } else {
        Image(systemName: model.isFollowing ? "location.fill" : "location")
      }
    }
    .accessibilityLabel(L("core_my_position"))
    // Double Tap: back to the position when neither the bottom bar nor the panel has an action of its own.
    .mainAction(app.path.isEmpty && !hasMainAction)
  }

  /// Double Tap is taken: by the bottom bar's button (a place's route, a start) or by the panel.
  private var hasMainAction: Bool {
    switch navigator.phase {
    case .preview, .navigating: true
    case .building: false
    case .idle: app.selection != nil || app.trailPreview != nil || app.wayPreview != nil || navigator.activity != nil
      || app.isShowingPhoneRoute
    }
  }

  /// The bands of the screen above and below its safe area, where the system puts the bars of buttons.
  private func toolbarBands(safe: CGRect) -> [CGRect] {
    let screen = WKInterfaceDevice.current().screenBounds
    var bands = [CGRect]()
    if safe.minY > screen.minY {
      bands.append(CGRect(x: screen.minX, y: screen.minY, width: screen.width, height: safe.minY - screen.minY))
    }
    if safe.maxY < screen.maxY {
      bands.append(CGRect(x: screen.minX, y: safe.maxY, width: screen.width, height: screen.maxY - safe.maxY))
    }
    return bands
  }

  /// A card or the buttons of a route being planned lie over the panel's lower part.
  private var isPanelLowerCovered: Bool {
    showsBottomCard || navigator.phase == .building || navigator.phase == .preview
  }

  private var showsPhoneRouteButtons: Bool {
    app.isShowingPhoneRoute && navigator.phase == .idle && navigator.activity == nil
  }

  /// What waits to be told; the core chooses the one (wearable::screen::GetNotice).
  private var waitingNotices: [WatchNotice] {
    let states: [(WatchNotice, Bool)] = [
      (.routeNotRestored, isTellingRouteNotRestored),
      (.rerouting, navigator.isRerouting),
      (.positionLost, navigator.isPositionLost || navigator.isWaitingToResume),
      (.wrongWay, navigator.isWrongWay),
      (.offRoute, navigationDetails?.distanceToRoute != nil),
      (.routeStart, navigator.isRouteStarted),
      (.stopReached, navigator.isStopReached),
      (.lap, navigator.lapNotice != nil),
      (.mark, navigator.markNotice != nil),
      (.daylight, navigator.daylightNotice != nil),
      (.placeAhead, navigator.nearAhead != nil),
    ]
    return states.filter(\.1).map(\.0)
  }

  @ViewBuilder private func noticePanel(_ notice: WatchNotice) -> some View {
    switch notice {
    case .routeNotRestored:
      // Continue of a navigation whose route could not be read back: a recording now, told once.
      StatusPanel(text: L("watch_route_not_restored"), systemImage: "exclamationmark.triangle.fill",
                  color: palette.warningSurface)
    case .rerouting:
      StatusPanel(text: L("watch_rerouting"), systemImage: nil, color: palette.warningSurface)
    case .positionLost:
      StatusPanel(text: L("watch_waiting_for_gps"), systemImage: nil, color: palette.warningSurface)
    case .wrongWay:
      StatusPanel(text: L("watch_turn_around"), systemImage: "arrow.uturn.backward", color: palette.warningSurface)
    case .offRoute:
      // Off the route the next turn is not the one to take: the way back instead, an arrow to the point of the route
      // ahead to rejoin it as the compass shows the north.
      let course = navigator.rejoinCourse
      StatusPanel(text: L("watch_off_route"),
                  systemImage: course == nil ? "exclamationmark.triangle.fill" : "location.north.fill",
                  color: palette.dangerSurface, imageRotation: course.map { $0 + model.northOnScreen } ?? 0,
                  value: navigationDetails?.distanceToRoute?.formatted)
    case .routeStart:
      StatusPanel(text: L("watch_route_start"), systemImage: "flag.fill", color: palette.goodSurface)
    case .stopReached:
      StatusPanel(text: L("watch_stop_reached"), systemImage: "checkmark.circle.fill", color: palette.goodSurface)
    case .lap:
      // A lap ended: its number and moving time, a few seconds.
      if let lap = navigator.lapNotice {
        LapPanel(lap: lap)
      }
    case .mark:
      if let mark = navigator.markNotice {
        MarkPanel(mark: mark)
      }
    case .daylight:
      // The finish after the sunset, newly: a few seconds.
      if let warning = navigator.daylightNotice {
        StatusPanel(text: warning.text, systemImage: "sun.horizon.fill",
                    color: warning.isDark ? palette.dangerSurface : palette.warningSurface)
      }
    case .placeAhead:
      // A place ahead is near, a few seconds.
      if let point = navigator.nearAhead {
        StatusPanel(text: point.title(stopName: nil), systemImage: point.kind.image, color: point.kind.color)
      }
    default:
      EmptyView()
    }
  }

  /// Of the route on the watch, or of the phone's navigation.
  private var navigationDetails: WatchNavigationDetails? {
    if showsPhoneRoute {
      return phone.details
    }
    return navigator.phase == .idle || navigator.isStartingAtOnce ? nil : navigator.details
  }

  /// The phone's also while the watch builds its route to follow it at once: they do not freeze.
  private var showsPhoneRoute: Bool {
    app.isShowingPhoneRoute && (navigator.phase == .idle || navigator.isStartingAtOnce)
  }

  private var isShowingError: Binding<Bool> {
    Binding(get: { navigator.errorKey != nil }, set: { isShown in
      if !isShown {
        navigator.errorKey = nil
      }
    })
  }
}

/// A region without a map on the watch in the middle of the screen, as the phone offers the country seen: its
/// name and size, and to download it; its progress while it downloads.
private struct MissingMapCard: View {
  @Environment(\.palette) private var palette
  let node: WatchCatalogNode
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var downloader: MapDownloader
  /// What the download brings: the world maps and the terrain with the first map too (the core's, as on Wear OS).
  @State private var size: Int64?

  var body: some View {
    HStack(spacing: 6) {
      VStack(alignment: .leading, spacing: 1) {
        MarqueeText(text: node.name)
          .font(.footnote.weight(.semibold))
        switch downloader.states[node.nodeId] {
        case .downloading(let progress):
          ProgressView(value: progress)
            .tint(palette.good)
        case .checking:
          ProgressView(value: 1)
            .tint(palette.good)
        default:
          Text((size ?? node.sizeBytes).formatted(.byteCount(style: .file)))
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      .task(id: node.nodeId) { size = await app.shownSizes([node.nodeId])[node.nodeId] }
      Spacer(minLength: 0)
      if downloader.states[node.nodeId] == nil || downloader.states[node.nodeId] == .failed {
        Button {
          // The same download set as its size, and the same free-space check, as the catalog's rows.
          Task {
            if let missing = await app.downloadIfFits([node]) {
              downloader.refuse([node.nodeId], missingBytes: missing)
            }
          }
        } label: {
          Image(systemName: "arrow.down.circle.fill")
            .font(.title2)
            .foregroundStyle(palette.good)
        }
        .buttonStyle(.plain)
        .accessibilityLabel(L("downloader_download_map"))
      }
      // As the place card's: the map around stays usable without the download.
      Button {
        app.declineMissingMap()
      } label: {
        Image(systemName: "xmark")
          .font(.footnote.weight(.semibold))
          .frame(width: 28, height: 28)
          .background(palette.primaryText.opacity(0.15), in: Circle())
      }
      .buttonStyle(.plain)
      .accessibilityLabel(L("close"))
    }
    .padding(.leading, 10)
    .padding(.trailing, 4)
    .padding(.vertical, 6)
    .background(palette.panel.opacity(0.8), in: RoundedRectangle(cornerRadius: 12))
  }
}

private struct NoMapsHint: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    Button {
      // During an outing the menu is not on the way back.
      app.path = navigator.activity == nil ? [.menu, .maps] : [.maps]
    } label: {
      Text(L("downloader_no_downloaded_maps_title"))
        .font(.footnote)
        .multilineTextAlignment(.center)
        .foregroundStyle(palette.primaryText)
        .padding(10)
        .background(palette.panel.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
    }
    .buttonStyle(.plain)
    .padding(.horizontal)
  }
}

extension WatchDistance {
  /// In meters, whatever the unit the phone sent.
  var meters: Double {
    switch unit {
    case .meters: value
    case .kilometers: value * 1000
    case .feet: value * 0.3048
    case .miles: value * 1609.344
    }
  }

  var formatted: String {
    let unit: UnitLength = switch self.unit {
    case .meters: .meters
    case .kilometers: .kilometers
    case .feet: .feet
    case .miles: .miles
    }
    // The phone sends rounded values in its units; the watch's own routes give exact meters.
    guard self.unit == .meters else {
      return Measurement(value: value, unit: unit)
        .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                                numberFormatStyle: .number.precision(.fractionLength(0 ... 1))))
    }
    // The core's, the same as on Wear OS: a rounding of its own wrote 995 m "1 000 m" beside "1 km" in one list.
    return MWMWatchMap.formattedDistance(value)
  }
}

extension WatchTurn {
  var systemImage: String {
    switch self {
    case .none, .straight, .startAtEndOfStreet: "arrow.up"
    case .right: "arrow.turn.up.right"
    case .sharpRight: "arrow.down.right"
    case .slightRight, .exitHighwayRight: "arrow.up.right"
    case .left: "arrow.turn.up.left"
    case .sharpLeft: "arrow.down.left"
    case .slightLeft, .exitHighwayLeft: "arrow.up.left"
    case .uTurnLeft: "arrow.uturn.down"
    case .uTurnRight: "arrow.uturn.down"
    case .enterRoundabout, .stayOnRoundabout, .leaveRoundabout: "arrow.triangle.2.circlepath"
    case .destination: "flag.checkered"
    }
  }
}

/// The pin of a tap, its foot on the point: the phone's bookmark pin (bookmark-default) in the red of its
/// selection.
/// The last frame of the map moved, turned and scaled to the camera by the screen's compositor, and what goes
/// over it at the screen's rate: the position and the dropped pin.
private struct MapLayerView: View {
  @ObservedObject var layer: MapLayer
  @EnvironmentObject private var model: MapModel
  let size: CGSize
  let pin: CLLocationCoordinate2D?

  var body: some View {
    ZStack {
      if let frame = layer.frame {
        let placement = layer.placement
        // Bigger than the screen, centered on it.
        if let projection = placement.projection {
          Image(decorative: frame.image, scale: model.scale)
            .projectionEffect(ProjectionTransform(inPoints(projection, of: frame)))
            .frame(width: size.width, height: size.height)
        } else {
          Image(decorative: frame.image, scale: model.scale)
            .scaleEffect(placement.scale, anchor: placement.anchor)
            .rotationEffect(.degrees(placement.rotation), anchor: placement.anchor)
            .offset(placement.offset)
            .frame(width: size.width, height: size.height)
        }
        MapLabelsView(layer: layer)
      } else {
        ProgressView()
          .frame(maxWidth: .infinity, maxHeight: .infinity)
      }
      if let position = layer.position {
        MyPositionMark(position: position)
          .position(position.point)
      }
      if let pin, let point = model.screenPoint(of: pin) {
        DroppedPin()
          .position(point)
      }
    }
    .frame(width: size.width, height: size.height)
  }

  /// The projection of the frame's pixels to the screen's in the points of the image itself, centered on the screen.
  private func inPoints(_ projection: simd_double3x3, of frame: MapLayer.Frame) -> simd_double3x3 {
    let scale = model.scale
    let x = (size.width - frame.sizePx.width / scale) / 2, y = (size.height - frame.sizePx.height / scale) / 2
    let toPixels = CGAffineTransform(scaleX: scale, y: scale)
    let toPoints = CGAffineTransform(translationX: -x, y: -y).scaledBy(x: 1 / scale, y: 1 / scale)
    return simd_double3x3(toPoints) * projection * simd_double3x3(toPixels)
  }
}

/// The user's position, over the circle of the accuracy: off navigation the dot in its white rim and the small triangle
/// just off the rim where the watch looks by the compass; navigating while moving the phone's arrow where the user goes,
/// in place of the dot (plan step 19).
private struct MyPositionMark: View {
  @Environment(\.palette) private var palette
  private static let radius: CGFloat = 6
  private static let rim: CGFloat = 2

  let position: MapLayer.Position

  var body: some View {
    ZStack {
      if position.accuracyRadius > Self.radius {
        Circle()
          .fill(palette.position.opacity(0x26 / 255.0))
          .frame(width: 2 * position.accuracyRadius, height: 2 * position.accuracyRadius)
      }
      if position.isPlain, let angle = position.angle {
        // A hairline under the fill: half of the stroke shows.
        PositionArrow(size: Self.radius * 1.5)
          .fill(palette.position)
          .background(PositionArrow(size: Self.radius * 1.5)
            .stroke(palette.positionRim, style: StrokeStyle(lineWidth: 1, lineJoin: .round)))
          .frame(width: 4 * Self.radius, height: 4 * Self.radius)
          .rotationEffect(.degrees(angle))
      } else if position.isWayArrow, let angle = position.angle {
        PositionArrow(size: Self.radius * 1.5)
          .stroke(palette.positionRim, style: StrokeStyle(lineWidth: 2.5, lineJoin: .round))
          .background(PositionArrow(size: Self.radius * 1.5).fill(palette.position))
          .frame(width: 4 * Self.radius, height: 4 * Self.radius)
          .rotationEffect(.degrees(angle))
      } else {
        if let angle = position.angle {
          // White on a thin blue edge (the stroke under the fill shows half its width): white reads on the dark map
          // and over the route's line, the edge on the light map.
          let base = Self.radius + Self.rim + LookTriangle.gap
          let triangle = LookTriangle(base: base)
          // Room for the tip and its edge.
          let reach = base + LookTriangle.height + LookTriangle.edge
          triangle
            .fill(palette.positionRim)
            .background(triangle.stroke(palette.position,
                                        style: StrokeStyle(lineWidth: 2 * LookTriangle.edge, lineJoin: .round)))
            .frame(width: 2 * reach, height: 2 * reach)
            .rotationEffect(.degrees(angle))
        }
        Circle()
          .fill(palette.positionRim)
          .frame(width: 2 * (Self.radius + Self.rim), height: 2 * (Self.radius + Self.rim))
        Circle()
          .fill(palette.position)
          .frame(width: 2 * Self.radius, height: 2 * Self.radius)
      }
    }
    // Lost, the last position known: dimmed.
    .opacity(position.isDimmed ? 0.4 : 1)
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }
}

/// Where the watch looks: a small triangle pointing up, its base the distance above the middle of its frame, about
/// half the dot's size; the base notched, so that the tip reads at any angle (PositionPainter.kt on Wear OS).
private struct LookTriangle: Shape {
  /// Between the white rim and the base.
  static let gap: CGFloat = 1.5
  static let width: CGFloat = 6
  static let height: CGFloat = 7.5
  static let notch: CGFloat = 1.5
  /// The blue edge around the white.
  static let edge: CGFloat = 1

  let base: CGFloat

  func path(in rect: CGRect) -> Path {
    let x = rect.midX, y = rect.midY - base
    var path = Path()
    path.move(to: CGPoint(x: x, y: y - Self.height))
    path.addLine(to: CGPoint(x: x + Self.width / 2, y: y))
    path.addLine(to: CGPoint(x: x, y: y - Self.notch))
    path.addLine(to: CGPoint(x: x - Self.width / 2, y: y))
    path.closeSubpath()
    return path
  }
}

/// The phone's arrow of the position, pointing up, around the middle of its frame.
private struct PositionArrow: Shape {
  let size: CGFloat

  func path(in rect: CGRect) -> Path {
    let x = rect.midX, y = rect.midY
    var path = Path()
    path.move(to: CGPoint(x: x, y: y - size))
    path.addLine(to: CGPoint(x: x + size * 0.75, y: y + size * 0.8))
    path.addLine(to: CGPoint(x: x, y: y + size * 0.35))
    path.addLine(to: CGPoint(x: x - size * 0.75, y: y + size * 0.8))
    path.closeSubpath()
    return path
  }
}

private struct DroppedPin: View {
  /// The pin's foot from its top, as a share of its height.
  private static let footShare = 26.9 / 30
  private static let height: CGFloat = 28

  var body: some View {
    // The place card under it tells the point. Without a name at all: hidden, the image was still read by its file's.
    Image(decorative: "ic_dropped_pin")
      .resizable()
      .scaledToFit()
      .frame(height: Self.height)
      .shadow(color: .black.opacity(0.4), radius: 1.5, y: 1)
      // The foot on the center.
      .offset(y: Self.height * (0.5 - Self.footShare))
      .allowsHitTesting(false)
      .accessibilityHidden(true)
  }
}

/// A long tap that shows its progress: a ring fills around the finger and the action runs once it is
/// full, whether the finger stays or not. Moving the finger makes it a drag.
@MainActor
final class LongPress: ObservableObject {
  static let duration = 1.0
  /// The ring shows after this: a tap does not flash it.
  static let ringDelay = 0.15
  /// A finger moving more than this drags the map.
  static let slop: CGFloat = 10

  @Published private(set) var ringLocation: CGPoint?
  @Published private(set) var progress = 0.0
  /// The long tap ran: the finger's release is not a tap.
  private(set) var hasFired = false
  private var start: CGPoint?
  private var task: Task<Void, Never>?

  func track(_ value: DragGesture.Value, action: @escaping (CGPoint) -> Void) {
    guard let start else {
      begin(at: value.startLocation, action: action)
      return
    }
    if task != nil, hypot(value.location.x - start.x, value.location.y - start.y) > Self.slop {
      cancel()
    }
  }

  func end() {
    cancel()
    start = nil
    // The tap gesture ends after this one: the flag lives a moment longer.
    if hasFired {
      Task { [weak self] in
        try? await Task.sleep(for: .milliseconds(300))
        self?.hasFired = false
      }
    }
  }

  private func begin(at location: CGPoint, action: @escaping (CGPoint) -> Void) {
    start = location
    hasFired = false
    task = Task { [weak self] in
      try? await Task.sleep(for: .seconds(Self.ringDelay))
      guard let self, !Task.isCancelled else { return }
      ringLocation = location
      withAnimation(.linear(duration: Self.duration - Self.ringDelay)) { progress = 1 }
      try? await Task.sleep(for: .seconds(Self.duration - Self.ringDelay))
      guard !Task.isCancelled else { return }
      WKInterfaceDevice.current().play(.click)
      hasFired = true
      task = nil
      ringLocation = nil
      progress = 0
      action(location)
    }
  }

  private func cancel() {
    task?.cancel()
    task = nil
    ringLocation = nil
    progress = 0
  }
}

/// The long tap's progress around the finger, in green.
private struct LongPressRing: View {
  @Environment(\.palette) private var palette
  let progress: Double

  var body: some View {
    ZStack {
      Circle()
        .stroke(palette.panel.opacity(0.35), lineWidth: 5)
      Circle()
        .trim(from: 0, to: progress)
        .stroke(palette.good, style: StrokeStyle(lineWidth: 5, lineCap: .round))
        .rotationEffect(.degrees(-90))
    }
    .frame(width: 58, height: 58)
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }
}

/// A slim compass needle, the north half red and the south one white, each in two tones split along its axis
/// as a lit relief.
struct CompassNeedle: View {
  var body: some View {
    ZStack {
      Facet(isLeft: true).fill(Color(red: 0.94, green: 0.34, blue: 0.29))
      Facet(isLeft: false).fill(Color(red: 0.79, green: 0.22, blue: 0.17))
      Group {
        Facet(isLeft: true).fill(Color(white: 0.78))
        Facet(isLeft: false).fill(Color(white: 0.96))
      }
      .rotationEffect(.degrees(180))
    }
    .frame(width: 8.5, height: 28)
  }

  /// A quarter of the needle: from its tip to the middle, on one side of its axis.
  private struct Facet: Shape {
    let isLeft: Bool

    func path(in rect: CGRect) -> Path {
      var path = Path()
      path.move(to: CGPoint(x: rect.midX, y: rect.minY))
      path.addLine(to: CGPoint(x: isLeft ? rect.minX : rect.maxX, y: rect.midY))
      path.addLine(to: CGPoint(x: rect.midX, y: rect.midY))
      path.closeSubpath()
      return path
    }
  }
}

/// A workout the killed app left: going on with it, saving it as it was or deleting it (owner's choice 5: always
/// asked). A navigation is called so, as the journal tells. In the same order as on Wear OS: Continue first and
/// prominent, Delete last and red, away from it.
private struct RecoveryNote: View {
  @Environment(\.palette) private var palette
  @ObservedObject var navigator: Navigator
  let onSave: () -> Void
  @State private var isAskingDelete = false

  var body: some View {
    // Within the safe area and clipped to it: the text never scrolls under the clock (watchos-2 N4), with no bar and
    // so no close button, which would leave the question unanswered.
    GeometryReader { geometry in
      ScrollView {
        content
      }
      .frame(width: geometry.size.width, height: geometry.size.height)
      .clipped()
    }
    .toolbar(.hidden, for: .navigationBar)
    .confirmationDialog(L("watch_delete_interrupted_question"), isPresented: $isAskingDelete,
                        titleVisibility: .visible) {
      Button(L("delete"), role: .destructive) { navigator.deleteRecovered() }
      Button(L("cancel"), role: .cancel) {}
    }
    .interactiveDismissDisabled()
  }

  private var content: some View {
    VStack(spacing: 8) {
      Text(L(navigator.recovered?.isNavigation == true ? "watch_navigation_interrupted" : "watch_workout_interrupted"))
        .font(.footnote)
        .multilineTextAlignment(.center)
      Button { navigator.continueRecovered() } label: { answer(L("continue_button")) }
        .buttonStyle(.borderedProminent)
        .tint(palette.good)
      Button(action: onSave) { answer(L("save")) }
      // It cannot be undone: asked once more, as on Wear OS.
      Button(role: .destructive) { isAskingDelete = true } label: { answer(L("delete")) }
        .foregroundStyle(palette.danger)
    }
  }

  private func answer(_ title: String) -> some View {
    Text(title)
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .frame(maxWidth: .infinity)
  }
}

/// The frames of what lies over the map, in the screen's points: the route's overview and a selected point keep clear
/// of them (wearable::screen::GetFreeArea).
struct MapControlFrames: PreferenceKey {
  static let defaultValue: [CGRect] = []

  static func reduce(value: inout [CGRect], nextValue: () -> [CGRect]) {
    value += nextValue()
  }
}

extension View {
  /// Lies over the map: what must stay seen keeps clear of it.
  func overMap() -> some View {
    background {
      GeometryReader { geometry in
        Color.clear.preference(key: MapControlFrames.self, value: [geometry.frame(in: .global)])
      }
    }
  }
}
