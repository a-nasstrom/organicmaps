import Combine
import CoreLocation
import SwiftUI

/// A route the user makes of points on the map (docs/WEARABLES_FEATURES.md, "A route by points"). What a touch does and
/// what the card tells is the core's (WatchRouteDraft); here its legs are found one after another beside the navigator,
/// which has no route yet, and the map shows it. Kept while its route is planned, to come back to it.
@MainActor
final class RouteDraft: ObservableObject {
  /// Of the way of travel the legs were found by.
  private struct Options: Equatable {
    let type: WatchRouteType
    let roads: WatchRoads
    let isFlat: Bool
    let isPaved: Bool

    init(type: WatchRouteType) {
      self.type = type
      roads = WatchRouter.avoidedRoads(for: type)
      isFlat = WatchRouter.prefersFlat(for: type)
      isPaved = WatchRouter.prefersPaved(for: type)
    }
  }

  private let navigator: Navigator
  private let map: MapModel
  private var subscriptions = Set<AnyCancellable>()
  private var core: WatchRouteDraft?
  private var options: Options?
  /// The leg the router looks for.
  private var soughtLeg: UInt32?
  /// The card's button became another one under the finger: not pressed again until then.
  private var isGuardedUntil = 0.0

  /// Nil without points.
  @Published private(set) var card: WatchDraftCard?
  @Published private(set) var pin: WatchDraftMark?
  /// The map before its route was shown on it whole.
  fileprivate var viewLeft: (center: CLLocationCoordinate2D, zoom: Double)?
  /// The cross would lose more than a point: asked first.
  @Published var isAsking = false
  /// The route is to start at the user, whose position is not known: asked whether to start at the first point.
  @Published var isAskingForStart = false
  /// The route asked about is a round one.
  fileprivate var isRoundAsked = false
  /// The position waited for is there: the route is to be made now, a round one or not.
  var onAwaited: ((Bool) -> Void)?

  init(navigator: Navigator, map: MapModel) {
    self.navigator = navigator
    self.map = map
    navigator.$phase
      .combineLatest(navigator.$activity, navigator.$waitingDestination)
      .map { $0 == .idle && $1 == nil && $2 == nil }
      .removeDuplicates()
      // The navigator tells it before it is so.
      .receive(on: DispatchQueue.main)
      .sink { [weak self] _ in
        guard let self else { return }
        // Not told while it was not open.
        if map.mayLocate {
          userDidMove(to: map.myLocation?.coordinate)
        }
        show()
      }
      .store(in: &subscriptions)
    map.user.$coordinate
      .sink { [weak self] in self?.userDidMove(to: $0) }
      .store(in: &subscriptions)
    map.$mayLocate
      .removeDuplicates()
      .dropFirst()
      .sink { [weak self] in
        self?.core?.setCanLocate($0)
        self?.show()
      }
      .store(in: &subscriptions)
  }

  private func userDidMove(to coordinate: CLLocationCoordinate2D?) {
    guard isOpen, let coordinate, core?.setUser(coordinate) == true else { return }
    show()
    if isWaiting {
      // The navigator is told of the position after the map.
      Task { self.takeAwaited() }
    }
  }

  private func takeAwaited() {
    guard isOpen, let isRound = core?.takeAwaited()?.boolValue else { return }
    onAwaited?(isRound)
  }

  fileprivate var asksForStart: Bool {
    core?.asksForStart == true
  }

  /// The points stay on the map; any touch of them ends it.
  func waitForUser() {
    core?.waitForUser(isRound: isRoundAsked)
    guardButton()
    didChange()
    // It came during the question.
    takeAwaited()
  }

  var isWaiting: Bool {
    core?.isWaiting == true
  }

  fileprivate var isRoundAwaited: Bool {
    core?.isRoundAwaited == true
  }

  fileprivate func makeRoute(isRound: Bool, isFromFirstPoint: Bool) -> WatchRoutePoints? {
    core?.makeRoute(isRound: isRound, isFromFirstPoint: isFromFirstPoint)
  }

  /// On the map: not while its route is planned or waits for the position, nor during an outing.
  var isOpen: Bool {
    core != nil && navigator.phase == .idle && navigator.activity == nil && navigator.waitingDestination == nil
  }

  func start(at coordinate: CLLocationCoordinate2D, name: String) {
    let core = WatchRouteDraft(start: coordinate, name: name)
    core.setCanLocate(map.mayLocate)
    if map.mayLocate, let user = map.myLocation?.coordinate {
      core.setUser(user)
    }
    self.core = core
    didChange()
  }

  /// Rather than at its first point; their position may be waited for.
  func start(atUser: Bool) {
    core?.startsAtUser = atUser
    guardButton()
    didChange()
  }

  /// Another route is planned, or the guidance starts.
  func drop() {
    guard core != nil else { return }
    core = nil
    isAsking = false
    isAskingForStart = false
    didChange()
  }

  /// Those of the route planned of them, as it was closed. True when one of them is new.
  func setRoute(_ points: WatchRoutePoints) -> Bool {
    let places = { Set((self.core?.route(isRound: false) ?? []).map { [$0.coordinate.latitude, $0.coordinate.longitude] }) }
    let known = places()
    core?.setRoute(points)
    didChange()
    return !places().isSubset(of: known)
  }

  /// Every point of it and all the way between them.
  var outline: [(Double, Double)] {
    core.map { WatchPolyline(coordinates: $0.outline).latLons } ?? []
  }

  /// The map stays as it is, moved only as far as a point at the screen's edge needs.
  func tap(atScreenPoint point: CGPoint) async {
    guard let tap = await map.tap(atScreenPoint: point), isOpen, let core else { return }
    let place = tap.touchedPlace
    core.tap(at: tap.coordinate, radiusMeters: tap.meters(ofPoints: WatchRouteDraft.tapReachPoints),
             place: place?.coordinate ?? tap.coordinate, name: place?.name ?? "")
    didChange()
    map.setFocus(core.pin?.coordinate, movesLeast: true)
  }

  /// A long tap: the mark in the map's middle, over what is under the finger.
  func pick(atScreenPoint point: CGPoint) async {
    guard let tap = await map.tap(atScreenPoint: point), isOpen, core?.canPut == true else { return }
    core?.stopWaiting()
    didChange()
    map.startPicking(at: tap.place?.coordinate ?? tap.coordinate)
  }

  func put(at coordinate: CLLocationCoordinate2D, name: String) {
    core?.put(at: coordinate, name: name)
    didChange()
  }

  func accept() {
    core?.accept()
    guardButton()
    didChange()
  }

  func remove() {
    core?.remove()
    guardButton()
    didChange()
  }

  /// One step back; with more to lose the user is asked.
  func close() {
    switch core?.cross {
    case .back:
      core?.back()
      didChange()
    case .ask: isAsking = true
    default: drop()
    }
  }

  var isButtonGuarded: Bool {
    ProcessInfo.processInfo.systemUptime < isGuardedUntil
  }

  private func guardButton() {
    isGuardedUntil = ProcessInfo.processInfo.systemUptime + WatchRouteDraft.buttonGuardSeconds
  }

  /// The router has other maps.
  func mapsDidChange() {
    core?.forgetLegs()
    didChange()
  }

  private func didChange() {
    if core?.isEmpty == true {
      core = nil
    }
    show()
  }

  private func show() {
    let options = Options(type: navigator.preferredType)
    if !isOpen {
      core?.stopWaiting()
    } else if options != self.options {
      self.options = options
      core?.forgetLegs()
    }
    card = core?.card
    pin = core?.pin
    let shown = isOpen ? core : nil
    map.setDraft(marks: shown?.marks ?? [], lines: shown?.lines ?? [])
    findLegs()
  }

  private func findLegs() {
    if let soughtLeg {
      // Of a point moved on, or of a draft dropped. The navigator stops it for a route of its own.
      if core?.isAwaited(soughtLeg) != true, navigator.phase == .idle {
        navigator.cancelDraftLeg()
      }
      return
    }
    guard isOpen, let core, let options, let leg = core.legToFind else { return }
    soughtLeg = leg.identifier
    Task {
      let found = await navigator.draftLeg(leg, type: options.type)
      soughtLeg = nil
      if let found, self.core === core, core.setLeg(found, for: leg.identifier) {
        show()
      } else {
        findLegs()
      }
    }
  }
}

/// What can be done with the first point: the route starts there or at the user, ends there too, or it goes.
struct DraftStartDial: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var draft: RouteDraft

  var body: some View {
    SpeedDial(name: "draft", label: L("watch_place_actions"), actions: actions, isOpen: $app.isPlaceDialOpen,
              isMain: false)
  }

  private var actions: [SpeedDialAction] {
    guard let card = draft.card else { return [] }
    let otherStart: SpeedDialAction? = switch card.otherStart {
    case .firstPoint:
      SpeedDialAction(id: 0, icon: AnyView(RouteIcon.start.image(size: 22)), label: L("p2p_from_here"),
                      color: palette.primaryText) { draft.start(atUser: false) }
    case .user:
      SpeedDialAction(id: 1, icon: AnyView(Image(systemName: "location.fill").font(.system(size: 18))),
                      label: L("watch_from_me"), color: palette.primaryText) { draft.start(atUser: true) }
    default: nil
    }
    let back = Image(systemName: "arrow.triangle.capsulepath").font(.system(size: 18))
    return [
      otherStart,
      card.canGoBack
        ? SpeedDialAction(id: 2, icon: AnyView(back), label: L("watch_back_here"), color: palette.good,
                          isEnabled: card.isEnabled) { app.makeDraftRoute(isRound: true) }
        : nil,
      SpeedDialAction(id: 3, icon: AnyView(RouteIcon.remove.image(size: 22)), label: L("delete"),
                      color: palette.primaryText, perform: draft.remove),
    ].compactMap { $0 }
  }
}

@MainActor
extension AppModel {
  /// "By points": the selected place is the first one.
  func startDraft() {
    guard let selection else { return }
    let name = selectionTitle
    dropShown()
    closePlace()
    draft.start(at: selection.coordinate, name: name)
  }

  /// The card's round button.
  func actOnDraft() {
    guard let card = draft.card, card.isEnabled, !draft.isButtonGuarded else { return }
    switch card.button {
    case .search: path = [.search]
    case .accept: draft.accept()
    case .build: makeDraftRoute(isRound: false)
    case .buildFromFirstPoint: buildDraft(isRound: draft.isRoundAwaited, isFromFirstPoint: true)
    case .remove: draft.remove()
    case .fromFirstPoint: draft.start(atUser: false)
    // Its own dial.
    case .ofStart: break
    @unknown default: break
    }
  }

  /// The user is asked first when it is to start at them and their position is not known yet.
  func makeDraftRoute(isRound: Bool) {
    guard draft.asksForStart else { return buildDraft(isRound: isRound, isFromFirstPoint: false) }
    draft.isRoundAsked = isRound
    draft.isAskingForStart = true
  }

  /// The answer to that question.
  func buildDraftFromFirstPoint() {
    buildDraft(isRound: draft.isRoundAsked, isFromFirstPoint: true)
  }

  /// One route from the user, or from the first point, through the others; the points stay to come back to them.
  func buildDraft(isRound: Bool, isFromFirstPoint: Bool) {
    guard let route = draft.makeRoute(isRound: isRound, isFromFirstPoint: isFromFirstPoint), let end = route.finish
    else { return }
    let stop = { (point: WatchRoutePoint) in
      Navigator.Stop(name: point.name.isEmpty ? Self.coordinatesText(point.coordinate) : point.name,
                     coordinate: point.coordinate)
    }
    let finish = stop(end)
    draft.viewLeft = (map.center, map.zoom)
    navigator.setStart(route.start.map(stop))
    navigator.plan(to: Navigator.Destination(name: finish.name, coordinate: finish.coordinate,
                                             type: navigator.preferredType), through: route.stops.map(stop))
    path = navigator.phase == .building ? [.routeOverview] : []
  }

  /// The position waited for came: as "Route to" waited for, its route comes over no other screen.
  func buildAwaitedDraft(isRound: Bool) {
    let shown = path
    buildDraft(isRound: isRound, isFromFirstPoint: false)
    if !shown.isEmpty {
      path = shown
    }
  }

  /// Its route is not to be: the points are on the map again, as they were in it, where the user had the map; with one
  /// more all of them are shown.
  func reopenDraft() {
    let points = navigator.takePointsLeft()
    guard draft.isOpen else { return }
    let hasNew = points.map(draft.setRoute) == true
    // The first point is no start of another route.
    navigator.setStart(nil)
    if let view = draft.viewLeft {
      draft.viewLeft = nil
      map.show(view.center, zoom: view.zoom)
    }
    if hasNew {
      showOnMap(draft.outline)
    }
    if path.last == .routeOverview {
      path.removeAll()
    }
  }
}
