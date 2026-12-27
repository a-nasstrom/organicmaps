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
  @ObservedObject var countdown: StartCountdown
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
    .fullScreenCover(isPresented: Binding(get: { countdown.shown != nil }, set: {
      if !$0 {
        countdown.cancel()
      }
    })) {
      StartCountdownScreen(countdown: countdown)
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
      // Nothing to choose: told once.
      QuestionScreen(image: "location.slash.fill", color: palette.accent, title: L("watch_location_off_title"),
                     text: L("watch_location_off_text")) {
        AnswerButton(title: L("ok"), kind: .main) { model.isTellingLocationOff = false }
      }
    }
    // Left for another screen or a route: no point is chosen any more.
    .onChange(of: !app.path.isEmpty || navigator.phase == .building || navigator.arrival != nil) { _, isLeft in
      if isLeft {
        model.cancelPicking()
      }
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
    // Opened for one action at once: back later, the map is looked at first.
    if !isShown || isLuminanceReduced {
      app.isPlaceDialOpen = false
      app.map.isZoomDialOpen = false
    }
  }
}

struct MapScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  /// This and the workout are read through the app: here for their changes.
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession
  /// The wrist is down: the screen stays on dimmed while the navigation's workout runs (Always On).
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  /// The user's language's. The map and the panel are never mirrored: the core places the position beside a panel at
  /// the left. What is told over the map keeps this direction.
  @Environment(\.layoutDirection) private var layoutDirection
  @AppStorage(WatchPanelForm.key) private var panelForm = WatchPanelForm.usual
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @State private var lastDrag: CGSize = .zero
  /// The route of a recovered navigation could not be restored: told for a while.
  @State private var isTellingRouteNotRestored = false
  @StateObject private var press = LongPress()
  /// The crown zooms the map: it gets the focus from the first frame's view (RootScreen).
  @FocusState private var hasCrown: Bool

  /// Double Tap is the panel's: nothing over the map has an action of its own.
  private var isPanelMain: Bool {
    app.path.isEmpty && panelShow == .whole && !model.isPicking
  }

  /// A card over the bottom of the map: the place, a trail, a way or a map to download.
  private var showsBottomCard: Bool {
    guard !model.isPicking else { return false }
    return (app.selection != nil && navigator.phase != .building)
      || app.isPreviewing
      || (app.missingMap != nil && app.selection == nil)
  }

  /// The system mirrors the bars, not the map under them: the menu, over the panel, stays at the left.
  private var isRightToLeft: Bool {
    layoutDirection == .rightToLeft
  }

  var body: some View {
    let panel = app.sidePanel
    let minimalPanel = isPanelMark ? app.minimalPanel : nil
    // The panel's part of the screen, in points: none of the small form's.
    let panelShare = minimalPanel?.share ?? panel?.share ?? 0
    let panelWidth = Self.width(ofShare: panelShare)
    let minimalFrame = minimalPanel.map { _ in
      MinimalPanelView.frame(isRaised: isMarkRaised)
    }
    // Under the raised mark, as far from it as it is from the screen's edge.
    let underMark = isMarkRaised ? minimalFrame.map { $0.maxY + $0.minX } : nil
    let notice = app.notice(beside: panel, isRouteNotRestored: isTellingRouteNotRestored)
    GeometryReader { geometry in
      ZStack {
        // With the wrist down the map is not drawn (AlwaysOnScreen over it).
        if !isLuminanceReduced {
          SpokenMap()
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
            if app.selection?.isLongTapped == true {
              // The finger goes on to a point beside: not by its tremble, less so while it is still down after the tap.
              let slop = press.hasFired ? 2 * LongPress.slop : LongPress.slop
              guard hypot(value.translation.width, value.translation.height) > slop else { return }
              app.startPicking()
              lastDrag = value.translation
            }
            // The finger still down after a long tap does not take the map from what it selected.
            guard !press.hasFired || model.isPicking else { return }
            // The finger's moves from where the drag began.
            let start = value.startLocation
            model.drag(from: CGPoint(x: start.x + lastDrag.width, y: start.y + lastDrag.height),
                       to: CGPoint(x: start.x + value.translation.width, y: start.y + value.translation.height))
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
            guard !model.isPicking else {
              model.pick(atScreenPoint: value.location)
              return
            }
            Task { await app.dropPin(atScreenPoint: value.location) }
          })
      )
      .simultaneousGesture(
        DragGesture(minimumDistance: 0)
          .onChanged { value in
            // The mark chooses while it is there. During an outing a hold selects nothing: no ring either.
            guard !model.isPicking, app.mayMapTapOpenCard else { return }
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
      .overlay {
        if model.isPicking, !isLuminanceReduced {
          PickMarkView(pick: model.pick)
            .position(model.pickMark)
        }
      }
      .focusable()
      .focused($hasCrown)
      .digitalCrownRotation($model.crownZoom, from: MWMWatchMap.minZoom, through: MWMWatchMap.maxZoom, by: 0.1,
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
    .onChange(of: bottomBarContent == nil, initial: true) { _, isEmpty in
      model.isBottomBarEmpty = isEmpty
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
        noMapsHint(beside: panelWidth)
      }
    }
    .overlay {
      if let places = model.zoomDial, !isLuminanceReduced, !app.isPlaceDialOpen {
        zoomDial(at: places)
      }
    }
    // Another card, route, place or screen over the map: folded.
    .onChange(of: [showsBottomCard, app.isPlaceDialOpen, model.isPicking,
                   routeStep != nil, navigator.phase == .navigating, navigator.activity != nil,
                   app.path.isEmpty, app.placeDetails != nil]) {
      model.isZoomDialOpen = false
    }
    .overlay(alignment: .topLeading) { panels(usual: panel, minimal: minimalPanel, frame: minimalFrame) }
    .onChange(of: app.selection != nil, initial: true) { _, isCardOpen in
      model.scaleRing.isCovered = isCardOpen
    }
    // The position is in the middle of the map's part.
    .onChange(of: panelShare, initial: true) { _, share in
      model.panelWidth = share
    }
    .onChange(of: minimalFrame, initial: true) { _, frame in
      model.minimalPanelFrame = frame
    }
    .overlay(alignment: .top) {
      Group {
        if notice != .none {
          // One at a time, over the map's part.
          NoticePanel(notice: notice)
            .environment(\.layoutDirection, layoutDirection)
            .padding(.leading, panelWidth)
        }
      }
      .overMap()
      // Below the top buttons and the clock: the safe area's top is under the bar of the buttons on every watch
      // (the Ultra's sits lower than a fixed offset).
      .padding(.horizontal, 4)
      .padding(.top, underMark ?? 0)
      .ignoresSafeArea(edges: underMark == nil ? [.horizontal, .bottom] : .all)
    }
    .seenNotice(notice, on: .map, isOnTop: app.path.isEmpty && app.placeDetails == nil)
    .environment(\.layoutDirection, .leftToRight)
    .overlay {
      GeometryReader { geometry in
        Group {
          if model.isPicking {
            if !isLuminanceReduced {
              PickPlate(pick: model.pick, isBesidePanel: panelWidth > 0)
                .environment(\.layoutDirection, layoutDirection)
                .padding(isRightToLeft ? .trailing : .leading, panelWidth)
            }
          } else if showsPlaceCard {
            // Kept under the open dial: without its frame the map would slide.
            PlaceCard(isBesidePanel: isPlaceBesidePanel)
              .padding(.horizontal, isPlaceBesidePanel ? 0 : placeInset - 6)
              .opacity(app.isPlaceDialOpen ? 0 : 1)
              .accessibilityHidden(app.isPlaceDialOpen)
              .padding(isRightToLeft ? .trailing : .leading, isPlaceBesidePanel ? panelWidth : 0)
          } else if showsTrailCard || routeStep != nil {
            // Below: a trail's with its arrows over it, the route's as it comes and goes.
            EmptyView()
          } else if app.wayPreview != nil, navigator.phase == .idle, navigator.activity == nil {
            WayPreviewCard()
          } else if let node = app.missingMap, app.selection == nil {
            MissingMapCard(node: node)
          }
        }
        .overMap()
        // Apart from the buttons under it.
        .padding(.horizontal, 6)
        .padding(.bottom, cardBottom(safeArea: geometry.safeAreaInsets.bottom))
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom)
      }
    }
    .overlay {
      GeometryReader { geometry in
        RouteCard(step: routeStep, other: showsPlaceCard ? .place : model.isPicking || showsTrailCard ? .card : nil,
                  panelWidth: hasSidePanel ? panelWidth : nil, inset: placeInset - 6)
          .padding(.horizontal, 6)
          .padding(.bottom, placeInset - geometry.safeAreaInsets.bottom)
          .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom)
      }
    }
    .overlay {
      if showsPlaceCard, !model.isPicking, !isLuminanceReduced {
        // Beside the panel, at the left in every language, on the map's side.
        PlaceDial()
          .environment(\.layoutDirection, isPlaceBesidePanel ? .leftToRight : layoutDirection)
      } else {
        trailCard(panelWidth: panelWidth)
      }
    }
    // Outside the overlays: a preference goes up only, and those of the panel and the card come from them.
    .onPreferenceChange(MapControlFrames.self) { frames in
      model.setControlFrames(isLuminanceReduced ? [] : frames)
    }
    .overlay {
      if isLuminanceReduced {
        AlwaysOnScreen(details: app.navigationDetails, state: app.sidePanel?.state ?? .current)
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
    // The dial's buttons come up to the clock: even an empty bar takes the taps over them.
    .toolbar(app.isPlaceDialOpen ? .hidden : .visible, for: .navigationBar)
    .toolbar {
      // The menu and the position together at the top; with the panel no menu button, but its place is kept: without it
      // the system moves the clock from the middle to over the panel.
      ToolbarItem(placement: isRightToLeft ? .topBarTrailing : .topBarLeading) {
        if panel != nil {
          // It takes the taps over the panel's top or the raised mark, not over the map.
          Color.clear
            .contentShape(Rectangle())
            .onTapGesture(perform: openFromPanel)
            .allowsHitTesting(hasSidePanel || isMarkRaised)
            .accessibilityHidden(true)
        } else if model.isPicking {
          // The menu's place is kept, for the clock.
          Color.clear
            .accessibilityHidden(true)
        } else if !isLuminanceReduced {
          Button {
            app.path.append(.menu)
          } label: {
            Image(systemName: "list.bullet")
          }
          .accessibilityLabel(L("menu"))
        }
      }
      ToolbarItem(placement: isRightToLeft ? .topBarLeading : .topBarTrailing) {
        if !isLuminanceReduced {
          if model.isPicking {
            Button(action: model.cancelPicking) {
              Image(systemName: "xmark")
            }
            .accessibilityLabel(L("close"))
          } else if showsPlaceCard {
            Button {
              app.selection = nil
            } label: {
              Image(systemName: "xmark")
            }
            .accessibilityLabel(L("close"))
          } else if let routeStep {
            Button {
              navigator.goBack(from: routeStep)
            } label: {
              Image(systemName: "xmark")
            }
            .accessibilityLabel(L("cancel"))
          } else {
            locationButton
          }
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

  /// From the capsule of a place to the screen's edges.
  private var placeInset: CGFloat {
    SpeedDialPlaces.inset(width: WKInterfaceDevice.current().screenBounds.width) - MapCardPlate.height / 2
  }

  /// Under a card: around the dial's main button or over it, or without anything there, clear of the screen's round
  /// corners: the safe area is taller for the system's bar.
  private func cardBottom(safeArea: CGFloat) -> CGFloat {
    if showsPlaceCard, !model.isPicking {
      return placeInset + (isPlaceBesidePanel ? MapCardPlate.height : 0) - safeArea
    }
    return bottomBarContent == nil ? -safeArea * 0.7 : 6
  }

  /// What the bar at the bottom holds; nothing on the plain map, where no bar is laid out.
  private enum BottomBar {
    case trail, way, phoneRoute
  }

  private var bottomBarContent: BottomBar? {
    switch navigator.phase {
    case _ where model.isPicking || showsPlaceCard || routeStep != nil: nil
    case .idle where app.trailPreview != nil: .trail
    case .idle where app.wayPreview != nil && navigator.activity == nil: .way
    case .idle where showsPhoneRouteButtons: .phoneRoute
    // The panel tells the outing, a card the route planned.
    case .navigating, .building, .preview, .idle: nil
    }
  }

  @ViewBuilder private func bottomBar(_ content: BottomBar) -> some View {
    switch content {
    case .trail:
      TrailPreviewButtons()
    case .way:
      WayPreviewButtons()
    case .phoneRoute:
      if hasSidePanel, !isRightToLeft {
        Spacer()
      }
      PhoneRouteButtons(isBesidePanel: hasSidePanel)
      if hasSidePanel, isRightToLeft {
        Spacer()
      }
    }
  }

  /// The zoom button, a setting: the + and the - it opens stay while the map is zoomed and moved. The core places them
  /// among the other controls, in the screen's points.
  private func zoomDial(at places: SpeedDialPlaces) -> some View {
    let action = { (id: Int, image: String, label: String, perform: @escaping () -> Void) in
      let icon = Image(systemName: image).font(.system(size: 17, weight: .semibold))
      // Not the symbol's name, which VoiceOver reads as "Add".
      return SpeedDialAction(id: id, icon: AnyView(icon), label: label, color: palette.primaryText, perform: perform)
    }
    return SpeedDial(name: "zoom", label: L("watch_zoom"),
                     actions: [action(0, "plus", L("zoom_in"), model.zoomIn),
                               action(1, "minus", L("zoom_out"), model.zoomOut)],
                     isOpen: $model.isZoomDialOpen, isMain: false,
                     staying: StayingDial(opener: "plus.forwardslash.minus", places: places,
                                          isDarkMap: model.isDarkMap))
  }

  /// Beside the zoom button; the panel leaves the words no room there: under it then, and not over its + and -.
  @ViewBuilder private func noMapsHint(beside panelWidth: CGFloat) -> some View {
    let zoom = model.zoomFrames.first
    let isUnder = panelWidth > 0 && zoom != nil
    if !isUnder || !model.isZoomDialOpen {
      NoMapsHint()
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .padding(.leading, panelWidth)
        .padding(.trailing, isUnder ? 0 : zoom.map { WKInterfaceDevice.current().screenBounds.width - $0.minX } ?? 0)
        .padding(.top, isUnder ? zoom?.maxY ?? 0 : 0)
        .ignoresSafeArea()
    }
  }

  /// The arrows to the other trails are at the sides of the map's part over it.
  @ViewBuilder private func trailCard(panelWidth: CGFloat) -> some View {
    if showsTrailCard {
      GeometryReader { geometry in
        VStack(spacing: 0) {
          TrailFlipButtons(isDarkMap: model.isDarkMap)
            .padding(.leading, panelWidth)
            // As the panel, in every language.
            .environment(\.layoutDirection, .leftToRight)
          TrailPreviewCard()
            .overMap()
            .padding(.horizontal, 6)
            .padding(.bottom, cardBottom(safeArea: geometry.safeAreaInsets.bottom))
        }
      }
    }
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
      Group {
        if model.isFollowing, model.isMapTurned {
          CompassNeedle()
            .rotationEffect(.degrees(model.northOnScreen))
            // Right to left the turn is mirrored: the east would be on the left.
            .environment(\.layoutDirection, .leftToRight)
        } else {
          Image(systemName: model.isFollowing ? "location.fill" : "location")
        }
      }
      .scaleEffect(model.isLocating ? 0.8 : 1)
      .overlay {
        if model.isLocating {
          LocatingRing()
        }
      }
    }
    .accessibilityLabel(L("core_my_position"))
    .accessibilityValue(model.isLocating ? L("watch_waiting_for_gps") : "")
    // Double Tap: back to the position when neither the bottom bar nor the panel has an action of its own.
    .mainAction(app.path.isEmpty && !hasMainAction)
  }

  /// Double Tap is taken: by a card's or the bottom bar's button or by the panel.
  private var hasMainAction: Bool {
    navigator.phase != .idle || app.selection != nil || app.trailPreview != nil || app.wayPreview != nil
      || navigator.activity != nil || app.isShowingPhoneRoute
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

  private var panelShow: WatchPanelShow {
    // The place's card and a route's being built are beside the usual panel, but over the map with the mark.
    let isUsual = panelForm == .usual
    return app.panelShow(hasCard: navigator.wantedPoint != nil || app.isPreviewing
      || (showsBottomCard && !(isUsual && showsPlaceCard)) || (!isUsual && navigator.phase == .building))
  }

  /// The panel is in its small form: by the setting, or as the core has it under a card.
  private var isPanelMark: Bool {
    panelForm == .minimal || panelShow == .mark
  }

  private var isMarkRaised: Bool {
    panelShow != .whole
  }

  /// Where the mark is only for a while, the usual panel slides out of the screen and back as the map's followed position
  /// goes to its new place.
  private func panels(usual: WatchSidePanel?, minimal: WatchMinimalPanel?, frame: CGRect?) -> some View {
    let screen = WKInterfaceDevice.current().screenBounds.size
    return ZStack(alignment: .topLeading) {
      if let minimal, let frame, !isLuminanceReduced {
        MinimalPanelView(panel: minimal, details: app.navigationDetails, isDarkMap: model.isDarkMap,
                         hasCards: navigator.activity != nil, isMain: isPanelMain, onOpen: openFromPanel)
          .overMap()
          .padding(.leading, frame.minX)
          .padding(.top, frame.minY)
          // The usual panel comes back over its place.
          .transition(.asymmetric(insertion: .opacity, removal: .identity))
      }
      if let usual, minimal == nil, !isLuminanceReduced {
        SidePanel(panel: usual, details: app.navigationDetails, width: Self.width(ofShare: usual.share),
                  hasCards: navigator.activity != nil, isMain: isPanelMain, onOpen: openFromPanel)
          .overMap()
          .transition(.move(edge: .leading))
      }
    }
    // The screen's own size: a panel that comes as the bottom bar goes would keep the height without the bar.
    .frame(width: screen.width, height: screen.height, alignment: .topLeading)
    .ignoresSafeArea()
    .animation(reduceMotion ? nil : .smooth(duration: MapModel.glideSeconds), value: isPanelMark)
  }

  private static func width(ofShare share: Double) -> CGFloat {
    (WKInterfaceDevice.current().screenBounds.width * share).rounded()
  }

  /// The place has no bar: its dial is there.
  private var showsPlaceCard: Bool {
    app.selection != nil && navigator.phase != .building
  }

  /// A place looked at beside the panel, of an outing or of the iPhone's navigation: its card, with its buttons, keeps
  /// to the map's part.
  private var isPlaceBesidePanel: Bool {
    app.selection != nil && (app.isOnOuting || hasSidePanel)
  }

  private var hasSidePanel: Bool {
    app.sidePanel != nil && !isPanelMark
  }

  /// What the card at the bottom asks or tells of the way to go; the last opened, a place or a trail, is over it.
  private var routeStep: RouteStep? {
    guard !model.isPicking, !showsPlaceCard, !showsTrailCard else { return nil }
    return navigator.step(canLocate: !model.isLocationDenied)
  }

  private var showsTrailCard: Bool {
    app.trailPreview != nil && navigator.phase == .idle && !showsPlaceCard && !model.isPicking
  }

  private var showsPhoneRouteButtons: Bool {
    app.isShowingPhoneRoute && navigator.phase == .idle && navigator.activity == nil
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
/// name and size, and to download it; its progress while it downloads, why it failed and to download it again.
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
        // The button beside it retries.
        DownloadLine(id: node.nodeId, sizeBytes: size ?? node.sizeBytes, tellsRetry: false)
          .font(.caption2)
      }
      .task(id: node.nodeId) { size = await app.shownSizes([node.nodeId])[node.nodeId] }
      Spacer(minLength: 0)
      // Not when the servers have no such file.
      if downloader.tap(on: node.nodeId) == .download {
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
        .buttonStyle(.touchTarget(top: 7, leading: 10, bottom: 7, trailing: 3))
        .accessibilityLabel(L(downloader.states[node.nodeId] == .failed ? "downloader_retry"
            : "downloader_download_map"))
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
      .buttonStyle(.touchTarget(top: 8, leading: 3, bottom: 8, trailing: 12))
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
        .minimumScaleFactor(0.8)
        .foregroundStyle(palette.primaryText)
        .padding(.vertical, 8)
        .padding(.horizontal, 6)
        .background(palette.panel.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
    }
    .buttonStyle(.plain)
    .padding(.horizontal, 2)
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
      PointDirectionView(direction: model.direction)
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
    .background(layer.frame?.background)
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

/// The position is looked for: a ring turning by the edge of its button, as on Wear OS. Still with Reduce Motion and under
/// the dimmed screen, of dashes then: an arc would look like something half done.
private struct LocatingRing: View {
  private static let width: CGFloat = 2.5
  private static let size = MapCircleStyle.size - width
  private static let dash = Double.pi * size / 20

  @Environment(\.palette) private var palette
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @State private var isTurned = false

  var body: some View {
    Group {
      if reduceMotion || isLuminanceReduced {
        Circle()
          .stroke(palette.primaryText, style: StrokeStyle(lineWidth: Self.width, dash: [Self.dash]))
      } else {
        Circle()
          .trim(from: 0, to: 0.28)
          .stroke(palette.primaryText, style: StrokeStyle(lineWidth: Self.width, lineCap: .round))
          .rotationEffect(.degrees(isTurned ? 360 : 0))
          .onAppear {
            withAnimation(.linear(duration: 1).repeatForever(autoreverses: false)) { isTurned = true }
          }
          .onDisappear { isTurned = false }
      }
    }
    .frame(width: Self.size, height: Self.size)
    .accessibilityHidden(true)
  }
}

/// The user's position by the core's sizes, over the circle of the accuracy: the dot and the arrow's tip beside it where
/// the watch looks; on an outing the arrow where the user goes (libs/wearable/position_mark.hpp).
private struct MyPositionMark: View {
  @Environment(\.palette) private var palette

  let position: MapLayer.Position

  var body: some View {
    ZStack {
      if position.accuracyRadius > position.dotRadius {
        circle(position.accuracyRadius, palette.position.opacity(0x26 / 255.0))
      }
      if position.dotRadius > 0 {
        circle(position.dotRadius + position.edge, palette.positionRim)
        circle(position.dotRadius, palette.position)
      }
      if position.arrowSize > 0 {
        let arrow = PositionArrow(size: position.arrowSize, offset: position.arrowOffset)
        let reach = position.arrowOffset + position.arrowSize + position.edge
        arrow
          .fill(palette.position)
          // Under the fill: the half of the stroke outside it shows.
          .background(arrow.stroke(palette.positionRim,
                                   style: StrokeStyle(lineWidth: 2 * position.edge, lineJoin: .round)))
          .frame(width: 2 * reach, height: 2 * reach)
          .rotationEffect(.degrees(position.angle))
      }
    }
    // Lost, the last position known: dimmed.
    .opacity(position.isDimmed ? 0.4 : 1)
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }

  private func circle(_ radius: CGFloat, _ color: Color) -> some View {
    Circle()
      .fill(color)
      .frame(width: 2 * radius, height: 2 * radius)
  }
}

/// The arrow of the position, pointing up, its middle the offset above the middle of its frame (PositionPainter.kt on
/// Wear OS).
private struct PositionArrow: Shape {
  let size: CGFloat
  let offset: CGFloat

  func path(in rect: CGRect) -> Path {
    let x = rect.midX, y = rect.midY - offset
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
    // Another start is another touch: the system does not tell the end of one it takes away.
    guard let start, start == value.startLocation else {
      cancel()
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
  @ObservedObject var navigator: Navigator
  let onSave: () -> Void
  @State private var isAskingDelete = false

  var body: some View {
    QuestionScreen(text: L(navigator.recovered?.isNavigation == true ? "watch_navigation_interrupted"
        : "watch_workout_interrupted")) {
      AnswerButton(title: L("continue_button"), kind: .main) { navigator.continueRecovered() }
      AnswerButton(title: L("save"), action: onSave)
      // It cannot be undone: asked once more, as on Wear OS.
      AnswerButton(title: L("delete"), kind: .destructive) { isAskingDelete = true }
    }
    .confirmationDialog(L("watch_delete_interrupted_question"), isPresented: $isAskingDelete,
                        titleVisibility: .visible) {
      Button(L("delete"), role: .destructive) { navigator.deleteRecovered() }
      Button(L("cancel"), role: .cancel) {}
    }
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
  func overMap(_ isOver: Bool = true) -> some View {
    background {
      GeometryReader { geometry in
        Color.clear.preference(key: MapControlFrames.self, value: isOver ? [geometry.frame(in: .global)] : [])
      }
    }
  }
}
