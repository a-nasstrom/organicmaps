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

  /// One question at a time, the system keeps no other: the workout a killed app left is asked about first; the
  /// iPhone's route waits for all (AppModel.holdsPhoneRoute), and they for it once it is asked about.
  private var mayAsk: Bool {
    navigator.recovered == nil && !app.isOfferingPhoneRoute
  }

  private var isShowingError: Binding<Bool> {
    Binding(get: { navigator.errorKey != nil && mayAsk }, set: { isShown in
      if !isShown {
        navigator.errorKey = nil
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
          case .trail(let trail): TrailScreen(trail: trail)
          case .routeOverview: RouteOverviewScreen()
          case .routeEnd(let end): RouteEndScreen(end: end)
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
          case .loopWish(let wish): LoopWishScreen(wish: wish)
          case .searchResults(let query, let isCategory): SearchResultsScreen(query: query, isCategory: isCategory)
          }
        }
    }
    // Before the system's requests, whatever screen asked: the position at the first start, Health and the motion
    // when a workout needs them, one after the other.
    .questionSheet(isPresented: Binding(get: { workout.isAskingHealth && mayAsk }, set: {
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
    .coversMap(countdown.shown != nil)
    // A workout the killed app left: only an answer ends the question, the workout paused until then.
    .questionSheet(isPresented: Binding(get: { navigator.recovered != nil }, set: { _ in })) {
      RecoveryNote(navigator: navigator) {
        // Kept by the user's choice: its summary does not ask again whether to keep a short one.
        app.isRecoverySaved = true
        navigator.saveRecovered()
        if navigator.arrival == nil {
          app.isRecoverySaved = false
        }
      }
    }
    .questionSheet(isPresented: Binding(get: { model.isAskingLocation && mayAsk }, set: {
      if !$0 {
        model.answerLocation(allow: false)
      }
    })) {
      AccessNote(image: "location.fill", color: palette.action, title: L("watch_location_access_title"),
                 text: L("watch_location_access_text"), answer: model.answerLocation)
    }
    .questionSheet(isPresented: Binding(get: { model.isTellingLocationOff && mayAsk },
                                        set: { model.isTellingLocationOff = $0 })) {
      // Nothing to choose: told once.
      let isSwitchedOff = model.isLocationSwitchedOff
      QuestionScreen(image: "location.slash.fill", color: palette.accent,
                     title: L(isSwitchedOff ? "watch_location_switched_off_title" : "watch_location_off_title"),
                     text: L(isSwitchedOff ? "watch_location_switched_off_text" : "watch_location_off_text")) {
        AnswerButton(title: L("ok"), kind: .main) { model.isTellingLocationOff = false }
      }
    }
    // Left for another screen or a route: no point is chosen any more.
    .onChange(of: !app.path.isEmpty || navigator.isBuilding || navigator.arrival != nil) { _, isLeft in
      if isLeft {
        model.cancelPicking()
      }
    }
    .onChange(of: navigator.phase == .navigating || navigator.activity != nil) { _, isActive in
      if isActive {
        model.tellLocationOffIfDenied()
      }
    }
    .questionSheet(isPresented: Binding(get: { model.isAskingMotion && !workout.isAskingHealth && mayAsk }, set: {
      if !$0 {
        model.answerMotion(allow: false)
      }
    })) {
      AccessNote(image: "figure.walk.motion", color: palette.good, title: L("watch_motion_access_title"),
                 text: L("watch_motion_access_text"), answer: model.answerMotion)
    }
    // Instead of the route that needs them: the maps to download, the route built when they are there. Over
    // the overview too, where another way of travel is chosen.
    .questionSheet(isPresented: Binding(get: { navigator.missingMaps?.blocksRoute == true && mayAsk },
                                        set: {
                                          if !$0 {
                                            navigator.dismissMissingMaps()
                                          }
                                        })) {
      MissingMapsScreen()
    }
    .questionAlert(navigator.errorKey.map(L) ?? "", isPresented: isShowingError) {
      Button(L("ok")) {}
    }
    // The rebuilds gave up for now (wearable::RouteRebuild): told once over whatever screen is open, as on Wear OS;
    // the watch still tries as the user moves on.
    .questionAlert(L(navigator.isNoMapToRebuild ? "watch_no_map_to_rebuild" : "watch_could_not_rebuild"),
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
    .coversMap(app.isOfferingPhoneRoute)
    .onChange(of: app.holdsPhoneRoute) { _, holds in
      if !holds {
        app.phoneRouteLetIn()
      }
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
    .onChange(of: app.isMapInView) { _, isInView in
      if isInView {
        app.mapInView()
      }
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
  @EnvironmentObject private var draft: RouteDraft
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

  /// Double Tap is the card's, beside either form of the panel.
  private var isStopAsked: Bool {
    if case .missedStop = card { true } else { false }
  }

  /// Double Tap is the panel's: nothing over the map has an action of its own.
  private var isPanelMain: Bool {
    app.path.isEmpty && panelShow == .whole && !isStopAsked
  }

  /// The system mirrors the bars, not the map under them: the menu, over the panel, stays at the left.
  private var isRightToLeft: Bool {
    layoutDirection == .rightToLeft
  }

  var body: some View {
    let panel = app.sidePanel
    let card = card
    let minimalPanel = isPanelMark ? app.minimalPanel : nil
    // The panel's part of the screen, in points: none of the small form's.
    let panelShare = minimalPanel?.share ?? panel?.share ?? 0
    let panelWidth = Self.width(ofShare: panelShare)
    let minimalFrame = minimalPanel.map { _ in MinimalPanelView.frame }
    let notice = app.notice(beside: panel, isRouteNotRestored: isTellingRouteNotRestored)
    GeometryReader { geometry in
      ZStack {
        // With the wrist down the map is not drawn (AlwaysOnScreen over it).
        if !isLuminanceReduced {
          SpokenMap()
          MapLayerView(layer: model.layer, size: geometry.size, pin: pin)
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
      .digitalCrownRotation(detent: $model.crownClick, from: MWMWatchMap.minZoom, through: MWMWatchMap.maxZoom,
                            by: MapModel.crownClickZoom, sensitivity: .medium, isContinuous: false,
                            isHapticFeedbackEnabled: true, onChange: { model.crownZoom = $0.offset })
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
    // The bar of the buttons at the top, laid out by the system: what the safe area leaves out.
    .overlay {
      GeometryReader { geometry in
        let safe = geometry.frame(in: .global)
        Color.clear.preference(key: MapControlFrames.self, value: toolbarBand(safe: safe))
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
      if let places = model.zoomDial, !isLuminanceReduced, !app.isPlaceDialOpen {
        zoomDial(at: places)
      }
    }
    // Another card, route, place or screen over the map: folded.
    .onChange(of: [app.showsPlaceCard, app.isPlaceDialOpen, navigator.phase == .navigating, navigator.activity != nil,
                   app.path.isEmpty, app.placeDetails != nil]) {
      model.isZoomDialOpen = false
    }
    .onChange(of: card) {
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
          // One at a time, over the map's part, beside the mark.
          NoticePanel(notice: notice)
            .environment(\.layoutDirection, layoutDirection)
            .overMap()
            .padding(.leading, minimalFrame?.maxX ?? panelWidth)
        }
      }
      // Below the top buttons and the clock: the safe area's top is under the bar of the buttons on every watch
      // (the Ultra's sits lower than a fixed offset).
      .padding(.horizontal, 4)
      .ignoresSafeArea(edges: [.horizontal, .bottom])
    }
    .seenNotice(notice, on: .map, isOnTop: app.path.isEmpty && app.placeDetails == nil)
    .environment(\.layoutDirection, .leftToRight)
    .overlay {
      GeometryReader { geometry in
        if app.showsPlaceCard, !model.isPicking {
          // Kept under the open dial: without its frame the map would slide.
          PlaceCard(isBesidePanel: isPlaceBesidePanel)
            .padding(.horizontal, isPlaceBesidePanel ? 0 : placeInset - 6)
            .opacity(app.isPlaceDialOpen ? 0 : 1)
            .accessibilityHidden(app.isPlaceDialOpen)
            .padding(isRightToLeft ? .trailing : .leading, isPlaceBesidePanel ? panelWidth : 0)
            .overMap()
            .padding(.horizontal, 6)
            // Around the dial's main button, or over it.
            .padding(.bottom, placeInset + (isPlaceBesidePanel ? MapCardPlate.height : 0)
              - geometry.safeAreaInsets.bottom)
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom)
        }
      }
    }
    .overlay {
      GeometryReader { geometry in
        OpenMapCard(pick: model.pick, kind: card, isPlaceShown: app.showsPlaceCard && !model.isPicking,
                    panelWidth: hasSidePanel ? panelWidth : nil, inset: placeInset - 6)
          // Kept under the open dial, as a place's.
          .opacity(app.isPlaceDialOpen ? 0 : 1)
          .accessibilityHidden(app.isPlaceDialOpen)
          .padding(.horizontal, 6)
          .padding(.bottom, placeInset - geometry.safeAreaInsets.bottom)
          .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom)
        if case .trail = card {
          // At the sides of the map's part, over the card. As the panel, in every language.
          TrailFlipButtons(isDarkMap: model.isDarkMap)
            .padding(.leading, panelWidth)
            .environment(\.layoutDirection, .leftToRight)
            .padding(.bottom, placeInset + MapCardPlate.height - geometry.safeAreaInsets.bottom)
        }
      }
    }
    .overlay {
      if app.showsPlaceCard, !model.isPicking, !isLuminanceReduced {
        // Beside the panel, at the left in every language, on the map's side.
        PlaceDial()
          .environment(\.layoutDirection, isPlaceBesidePanel ? .leftToRight : layoutDirection)
      } else if card == .draft, draft.card?.button == .ofStart, !isLuminanceReduced {
        DraftStartDial()
          .environment(\.layoutDirection, layoutDirection)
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
    .questionDialog(L("watch_back_at_start"), isPresented: $navigator.isOfferingEndAtStart) {
      Button(L("navigation_stop_button"), role: .destructive) { navigator.stop() }
      Button(L("cancel"), role: .cancel) {}
    }
    .questionDialog(L("watch_delete_points_question"), isPresented: $draft.isAsking) {
      Button(L("delete"), role: .destructive, action: draft.drop)
      Button(L("cancel"), role: .cancel) {}
    }
    .questionDialog(L("watch_no_location"), isPresented: $draft.isAskingForStart) {
      Button(String(format: L("watch_from_point"), "A"), action: app.buildDraftFromFirstPoint)
      Button(L("watch_wait_for_gps"), action: draft.waitForUser)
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
    .coversMap(navigator.arrival != nil)
    // The dial's buttons come up to the clock: even an empty bar takes the taps over them.
    .toolbar(app.isPlaceDialOpen ? .hidden : .visible, for: .navigationBar)
    .toolbar {
      // The menu and the position together at the top; with the panel no menu button, but its place is kept: without it
      // the system moves the clock from the middle to over the panel.
      ToolbarItem(placement: isRightToLeft ? .topBarTrailing : .topBarLeading) {
        if panel != nil {
          // It takes the taps over the panel's top or the mark, not over the map. After a return to the map the bar lays
          // it out by its own width, 10 points for a color alone: it is of the bar's largest circle, the Ultra's.
          Color.clear
            .frame(idealWidth: 37, maxWidth: .infinity, maxHeight: .infinity)
            .contentShape(Rectangle())
            .onTapGesture(perform: openFromPanel)
            .accessibilityHidden(true)
        } else if model.isPicking || draft.isOpen {
          // The menu's place is kept, for the clock.
          Color.clear
            .accessibilityHidden(true)
        } else if !isLuminanceReduced {
          Button {
            app.path.append(.menu)
          } label: {
            Image(systemName: "list.bullet")
              .onMapBar(isDarkMap: model.isDarkMap)
          }
          .accessibilityLabel(L("menu"))
        }
      }
      ToolbarItem(placement: isRightToLeft ? .topBarLeading : .topBarTrailing) {
        if !isLuminanceReduced {
          if let card, card != .noMaps {
            closeButton(closeLabel(of: card)) { app.close(card) }
          } else if app.showsPlaceCard {
            closeButton(L("close")) { app.selection = nil }
          } else {
            locationButton
          }
        }
      }
    }
    .sheet(item: $app.placeDetails) { place in
      PlaceScreen(place: place)
    }
    .questionAlert(L("watch_iphone_not_reachable"), isPresented: $app.isPhoneStopUnreachable) {
      Button(L("ok")) {}
    }
    .modifier(LostPhoneQuestion())
  }

  private var pin: MapPin? {
    if draft.isOpen {
      return draft.pin.map { MapPin(coordinate: $0.coordinate, letter: $0.letter) }
    }
    return app.pin.map { MapPin(coordinate: $0) }
  }

  /// From the capsule of a place to the screen's edges.
  private var placeInset: CGFloat {
    SpeedDialPlaces.inset(width: WKInterfaceDevice.current().screenBounds.width) - MapCardPlate.height / 2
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

  /// The outing's cards; the rest of the app is for after it (the owner's choice). The phone's route has none here: the
  /// menu.
  private func openFromPanel() {
    app.path.append(navigator.activity == nil ? .menu : .navigationStats)
  }

  /// "My position": back to the position, then a tap turns the map along the compass (along the way while
  /// navigating) and back north up. Its own sign, the position's arrow; while the map turns, a compass, as on Wear OS.
  private var locationButton: some View {
    Button(action: model.tapPositionButton) {
      Group {
        if let face = model.compassFace {
          CompassButtonFace(face: face)
        } else {
          Image(systemName: model.isFollowing ? "location.fill" : "location")
        }
      }
      .scaleEffect(model.isLocating ? 0.8 : 1)
      .onMapBar(isDarkMap: model.isDarkMap)
      .overlay {
        if model.isLocating {
          LocatingRing()
        }
      }
    }
    .accessibilityLabel(L("core_my_position"))
    .accessibilityValue(model.isLocating ? L("watch_waiting_for_gps") : model.compassFace?.name ?? "")
    // Double Tap: back to the position when neither the card nor the panel has an action of its own.
    .mainAction(app.path.isEmpty && !hasMainAction)
  }

  /// Double Tap is taken: by a card's button or by the panel.
  private var hasMainAction: Bool {
    navigator.phase != .idle || app.selection != nil || card != nil || navigator.activity != nil
      || app.isShowingPhoneRoute
  }

  /// The band of the screen above its safe area, where the system puts the bar of buttons.
  private func toolbarBand(safe: CGRect) -> [CGRect] {
    let screen = WKInterfaceDevice.current().screenBounds
    guard safe.minY > screen.minY else { return [] }
    return [CGRect(x: screen.minX, y: screen.minY, width: screen.width, height: safe.minY - screen.minY)]
  }

  private var panelShow: WatchPanelShow {
    // The place's card, a route's being built, the question of a stop and the one without maps are beside the usual
    // panel, but over the map with the mark.
    let isBesideUsual = card.map { $0 == .step(.building) || $0 == .noMaps || isStopAsked } ?? app.showsPlaceCard
    return app.panelShow(hasCard: isBesideUsual ? panelForm != .usual : card != nil)
  }

  /// The panel is in its small form: by the setting, or as the core has it under a card.
  private var isPanelMark: Bool {
    panelForm == .minimal || panelShow == .mark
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
        SidePanel(panel: usual, details: app.navigationDetails, toStartTitle: navigator.toStartTitle,
                  width: Self.width(ofShare: usual.share),
                  hasCards: navigator.activity != nil, isMain: isPanelMain, onOpen: openFromPanel)
          .overMap()
          .transition(.move(edge: .leading))
      }
    }
    // The screen's own size: a panel that comes would keep the height without the bar.
    .frame(width: screen.width, height: screen.height, alignment: .topLeading)
    .ignoresSafeArea()
    .animation(reduceMotion ? nil : .smooth(duration: MapModel.glideSeconds), value: isPanelMark)
  }

  private static func width(ofShare share: Double) -> CGFloat {
    (WKInterfaceDevice.current().screenBounds.width * share).rounded()
  }

  /// A place looked at beside the panel, of an outing or of the iPhone's navigation: its card, with its buttons, keeps
  /// to the map's part.
  private var isPlaceBesidePanel: Bool {
    app.selection != nil && (app.isOnOuting || hasSidePanel)
  }

  private var hasSidePanel: Bool {
    app.sidePanel != nil && !isPanelMark
  }

  private var card: MapCardKind? {
    app.card
  }

  private func closeButton(_ label: String, action: @escaping () -> Void) -> some View {
    Button(action: action) {
      Image(systemName: "xmark")
        .onMapBar(isDarkMap: model.isDarkMap)
    }
    .accessibilityLabel(label)
  }

  private func closeLabel(of card: MapCardKind) -> String {
    switch card {
    case .step: L("cancel")
    case .phoneRoute: L("watch_hide_on_watch")
    default: L("close")
    }
  }
}

/// The iPhone that sent its route went quiet while it navigates (PhoneLink.isPhoneLost): the watch goes on by itself
/// along the same route, as a walk or a ride by its kind, or hides it. Asked once until the iPhone is back; when it
/// comes back unanswered, the question goes and nothing else moves.
private struct LostPhoneQuestion: ViewModifier {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink

  func body(content: Content) -> some View {
    content
      .questionAlert(L("watch_iphone_not_connected"), isPresented: isAsking) {
        Button(L("watch_go_on_with_watch")) {
          phone.answerLostPhone()
          app.followPhoneRoute()
        }
        Button(L("watch_hide_on_watch"), role: .cancel) {
          phone.answerLostPhone()
          app.hidePhoneRoute()
        }
      }
      .onChange(of: isAsking.wrappedValue) { _, isAsking in
        if isAsking {
          WristTaps.play(.notification)
        }
      }
  }

  private var isAsking: Binding<Bool> {
    Binding(get: { app.isPhoneGuiding && phone.asksAboutLostPhone }, set: { isShown in
      if !isShown {
        phone.answerLostPhone()
      }
    })
  }
}

extension WatchDistance {
  /// A distance to a route in each unit it is told in, as wide as it becomes, its digits all of one width.
  var widest: [WatchDistance] {
    switch unit {
    case .meters, .kilometers: [250, 8800].map { WatchDistance(value: $0, unit: .meters) }
    case .feet, .miles: [WatchDistance(value: 888, unit: .feet), WatchDistance(value: 8.8, unit: .miles)]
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
  let pin: MapPin?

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
      if let pin, let point = model.screenPoint(of: pin.coordinate) {
        DroppedPin(letter: pin.letter)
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
  private static let dashes = 10.0

  @Environment(\.palette) private var palette
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @State private var isTurned = false

  var body: some View {
    GeometryReader { geometry in
      let size = geometry.size.height - Self.width
      ring(size: size)
        .frame(width: size, height: size)
        .position(x: geometry.size.width / 2, y: geometry.size.height / 2)
    }
    .accessibilityHidden(true)
  }

  @ViewBuilder
  private func ring(size: CGFloat) -> some View {
    if reduceMotion || isLuminanceReduced {
      Circle()
        .stroke(palette.primaryText,
                style: StrokeStyle(lineWidth: Self.width, dash: [.pi * size / (2 * Self.dashes)]))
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

/// Of the place selected by a tap, or of the next point of a route by points, with its letter.
private struct MapPin {
  let coordinate: CLLocationCoordinate2D
  var letter: String?
}

private struct DroppedPin: View {
  /// The pin's foot from its top, as a share of its height.
  private static let footShare = 26.9 / 30
  private static let height: CGFloat = 28

  let letter: String?

  var body: some View {
    // The place card under it tells the point. Without a name at all: hidden, the image was still read by its file's.
    Image(decorative: "ic_dropped_pin")
      .resizable()
      .scaledToFit()
      .frame(height: Self.height)
      .overlay(alignment: .top) {
        if let letter {
          // In place of the white dot.
          let head = Self.height * 21 / 30
          Text(letter)
            .font(.system(size: 12, weight: .bold))
            .foregroundStyle(.white)
            .frame(width: head - 4, height: head - 4)
            .background(Color(argb: 0xFFE5_3935), in: Circle())
            .padding(.top, 2)
        }
      }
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
      WristTaps.click()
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

private extension View {
  /// The sign of a button of the system's bar over the map. On a light map the system's glass is light, and the signs
  /// are white: a darker disc is under them, of the circle's own size, or a lighter ring is left around it.
  func onMapBar(isDarkMap: Bool) -> some View {
    // The height the bar offers, that of its circle: another on each watch.
    frame(idealHeight: MapCircleStyle.size, maxHeight: .infinity)
      .background {
        if !isDarkMap {
          MapBarDisc()
        }
      }
  }
}

private struct MapBarDisc: View {
  private static let opacity = 0.35

  @Environment(\.palette) private var palette

  var body: some View {
    Circle()
      .fill(palette.panel.opacity(Self.opacity))
      .aspectRatio(1, contentMode: .fill)
  }
}
