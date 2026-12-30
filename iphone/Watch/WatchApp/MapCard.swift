import SwiftUI

/// The plate of the one card at the bottom of the map: a capsule with room for a round button in its end, or, beside a
/// panel, a small one with the button under it. Opaque: a label of the map showed through its small second line.
struct MapCardPlate: ViewModifier {
  @Environment(\.palette) private var palette
  let isBesidePanel: Bool
  /// Of its width, from around the button alone; its place for the map is the whole one from the start.
  var share = 1.0

  /// Around the button, 5 points from its disc.
  static let height: CGFloat = 50

  func body(content: Content) -> some View {
    content
      .padding(.leading, isBesidePanel ? 10 : 16)
      .padding(.trailing, isBesidePanel ? 6 : Self.height)
      .padding(.vertical, 5)
      .frame(minHeight: isBesidePanel ? 0 : Self.height)
      .background(alignment: .trailing) {
        GeometryReader { geometry in
          let width = geometry.size.width
          RoundedRectangle(cornerRadius: isBesidePanel ? 14 : Self.height / 2)
            .fill(palette.panel)
            .frame(width: isBesidePanel ? width : Self.height + max(share, 0) * (width - Self.height))
            .frame(maxWidth: .infinity, alignment: .trailing)
        }
      }
  }
}

/// What a card tells and its one button: blue goes on, green starts, red removes, a wait shows the system's spinner in
/// its place, a download its progress.
struct MapCardContent: Hashable {
  struct Line: Hashable {
    let text: String
    /// Said by VoiceOver in its place.
    var spoken: String?
    var isError = false
  }

  enum Main: Hashable {
    case wait
    /// From 0 to 1.
    case progress(Double)
    case goOn(systemImage: String, label: String)
    case start(systemImage: String, label: String)
    case remove(label: String)
    /// Blue too, as on the place's dial.
    case place(WatchPlaceAction)

    /// The same while only the progress changes.
    var face: Main {
      if case .progress = self { .progress(0) } else { self }
    }
  }

  let title: Line
  /// The title is what a route is chosen by, its length: large.
  var isNumber = false
  /// Without it the title is in the middle of the height.
  var details: Line?
  var main: Main?
  /// Not until it is known what the button acts on; the button is there.
  var isKnown = true
  /// The button has nothing to do now, unlike the words.
  var isMainEnabled = true
}

extension MapCardContent {
  /// Not by Double Tap: too easy to do unseen.
  var isRemoval: Bool {
    if case .remove = main { true } else { false }
  }
}

/// Two lines of words and one round main button, in the place of the dial of a place's card; the cross is at the
/// screen's top. From one content to the next the card stays, they cross-fade. It grows out of its button and goes back
/// into it: by `share` the plate, the words once there is room for them.
struct MapCard: View, Animatable {
  @Environment(\.palette) private var palette
  @Environment(\.layoutDirection) private var layoutDirection
  let content: MapCardContent
  /// Of what it tells: the words of another cross-fade, those of the same change in place.
  let id: AnyHashable
  /// Too narrow for the button beside the words, it is under them.
  let isBesidePanel: Bool
  /// Whether Double Tap is the card's.
  let isMain: Bool
  /// How much of the card has come.
  var share: Double
  /// Nothing of it is pressed or read any more; the button goes last.
  let isLeaving: Bool
  /// A tap on the words, and what it does.
  var onOpen: (() -> Void)?
  let openHint: String
  let onMain: () -> Void

  nonisolated var animatableData: Double {
    get { share }
    set { share = newValue }
  }

  var body: some View {
    Group {
      if isBesidePanel {
        VStack(alignment: .trailing, spacing: 0) {
          words.environment(\.layoutDirection, layoutDirection)
          button
        }
        // On the map's side: the panel is at the left in every language.
        .environment(\.layoutDirection, .leftToRight)
      } else {
        words.overlay(alignment: .trailing) { button }
      }
    }
    .allowsHitTesting(!isLeaving)
    .accessibilityHidden(isLeaving)
  }

  /// Of what comes or goes in this part of the card's way.
  private func opacity(from start: Double, to end: Double) -> Double {
    min(max((share - start) / (end - start), 0), 1)
  }

  private var words: some View {
    // Not a Group: the plate is one for both, it does not fade with the words.
    ZStack {
      if let onOpen {
        Button(action: onOpen) { lines }
          .buttonStyle(.touchTarget(top: 6, leading: 10, bottom: 6))
          .accessibilityHint(openHint)
          .disabled(!content.isKnown)
      } else {
        lines
      }
    }
    .opacity(opacity(from: 0.5, to: 1))
    .modifier(MapCardPlate(isBesidePanel: isBesidePanel, share: share))
    .opacity(isLeaving ? opacity(from: 0, to: 0.2) : 1)
  }

  private var lines: some View {
    ZStack(alignment: .leading) {
      VStack(alignment: .leading, spacing: 0) {
        line(content.title)
          .font(content.isNumber ? .title3.weight(.bold) : .footnote.weight(.semibold))
        if let details = content.details {
          line(details)
            .font(content.isNumber ? .footnote : .caption2.monospacedDigit())
            .foregroundStyle(details.isError ? AnyShapeStyle(palette.danger) : AnyShapeStyle(.secondary))
        }
      }
      .id(id)
      .transition(.opacity)
    }
    .frame(maxWidth: .infinity, alignment: .leading)
  }

  /// Of one size however long, as a place's name on the same plate: too long, it runs.
  private func line(_ line: MapCardContent.Line) -> some View {
    MarqueeText(text: line.text, spoken: line.spoken)
  }

  private var button: some View {
    ZStack {
      if let main = content.main {
        face(main)
          .id(main.face)
          .transition(.opacity)
      }
    }
    .frame(width: MapCardPlate.height, height: MapCardPlate.height)
    .opacity(isLeaving ? opacity(from: 0, to: 0.2) : 1)
  }

  @ViewBuilder private func face(_ main: MapCardContent.Main) -> some View {
    switch main {
    case .wait:
      ProgressView()
        .frame(width: 40, height: 40)
        .background(palette.primaryText.opacity(0.15), in: Circle())
        // Under the words it is over the map itself.
        .background(palette.panel, in: Circle())
        // The words tell it.
        .accessibilityHidden(true)
    case .progress(let share):
      ProgressView(value: share)
        .progressViewStyle(.circular)
        .tint(palette.good)
        .frame(width: 40, height: 40)
        .background(palette.panel, in: Circle())
        .accessibilityHidden(true)
    case .goOn(let systemImage, let label):
      button(label, tint: palette.action) { symbol(systemImage) }
    case .start(let systemImage, let label):
      button(label, tint: palette.goodSurface) { symbol(systemImage) }
    case .remove(let label):
      button(label, tint: palette.dangerSurface) { symbol("trash") }
    case .place(let action):
      button(action.title(ofRoutePoint: nil), tint: palette.action) { action.icon.image(size: 22) }
    }
  }

  private func symbol(_ systemImage: String) -> some View {
    Image(systemName: systemImage)
      .font(.system(size: 18, weight: .bold))
  }

  private func button(_ label: String, tint: Color, @ViewBuilder icon: () -> some View) -> some View {
    Button(action: onMain) {
      icon()
        .foregroundStyle(.white)
    }
    .buttonStyle(RoundButtonStyle(tint: tint))
    .accessibilityLabel(label)
    .disabled(!content.isKnown || !content.isMainEnabled)
    .mainAction(isMain && content.isKnown && content.isMainEnabled && !content.isRemoval)
  }
}

/// What the one card at the bottom of the map is of, as MapCardKind on Wear OS; a place has its own, with a dial.
enum MapCardKind: Hashable {
  /// Under the mark, while a point is chosen.
  case point
  /// Points of the map, one after another, to make a route of.
  case draft
  case trail(ObjectIdentifier)
  case step(RouteStep)
  /// Passed by and left behind: whether to skip it.
  case missedStop(UUID)
  /// Of a past workout.
  case way
  /// The iPhone's before the start; while it guides, the panel and the menu have it.
  case phoneRoute
  case missingMap(id: String)
  case noMaps
}

@MainActor
extension AppModel {
  /// The last opened is over the rest, its cross brings back the one before. A map is offered by itself: only without
  /// anything the user opened.
  var card: MapCardKind? {
    if map.isPicking {
      return .point
    }
    if draft.isOpen {
      return .draft
    }
    if showsPlaceCard {
      return nil
    }
    let isIdle = navigator.phase == .idle
    // As a place's, over a planned route too.
    if !navigator.isBuilding, let trail = trailPreview?.trail {
      return .trail(ObjectIdentifier(trail))
    }
    if let step = navigator.step(canLocate: !map.isLocationDenied) {
      return .step(step)
    }
    if let asked = navigator.askedStop {
      return .missedStop(asked.stop.id)
    }
    if isIdle, navigator.activity == nil, !isPhoneGuiding {
      if wayPreview != nil {
        return .way
      }
      if isShowingPhoneRoute {
        return .phoneRoute
      }
      // Downloaded, it is no longer offered at once.
      if let missingMap, !hasMap(missingMap.nodeId) {
        return .missingMap(id: missingMap.nodeId)
      }
    }
    return map.hasMaps ? nil : .noMaps
  }

  var showsPlaceCard: Bool {
    selection != nil && !navigator.isBuilding
  }

  /// To the map, to the points of a route by points there; from a round trip, to the others found with it; from an end
  /// of one to look for, to its settings.
  func goBack(from step: RouteStep) {
    if navigator.wantedEnd?.isOfLoop == true, case .ask = step {
      navigator.wantedEnd = nil
      path = [.loop]
      return
    }
    let loop = navigator.goBack(from: step)
    path = loop.map { foundLoops?.loops.contains($0) == true } == true ? [.loop] : []
  }

  /// One step back.
  func close(_ card: MapCardKind) {
    switch card {
    case .point: map.cancelPicking()
    case .draft: draft.close()
    case .trail: trailPreview = nil
    case .step(let step):
      goBack(from: step)
    case .missedStop: navigator.keepAskedStop()
    case .way: hideShownWay()
    case .phoneRoute: hidePhoneRoute()
    case .missingMap: declineMissingMap()
    case .noMaps: break
    }
  }
}

/// The card of what is open over the map: it grows out of its button and goes back into it.
struct OpenMapCard: View {
  private struct Shown: Equatable {
    let kind: MapCardKind
    let content: MapCardContent
    /// The panel beside, nil without it.
    let panelWidth: CGFloat?

    var id: [AnyHashable] { [kind, content.main?.face] }
  }

  private struct Asked: Equatable {
    let card: Shown?
    let isPlaceShown: Bool
  }

  private struct Place: Equatable {
    let kind: MapCardKind
    let panelWidth: CGFloat?
    let top: CGFloat
  }

  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @Environment(\.layoutDirection) private var layoutDirection
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var downloader: MapDownloader
  @EnvironmentObject private var draft: RouteDraft
  @ObservedObject var pick: PointPick
  let kind: MapCardKind?
  /// Its card is the same plate in the same place: the one becomes the other.
  let isPlaceShown: Bool
  let panelWidth: CGFloat?
  /// From the screen's sides without a panel.
  let inset: CGFloat

  /// On the screen: the last one while it goes.
  @State private var shown: Shown?
  @State private var share = 0.0
  /// Of the card on the screen, with what it is of: another card's place is not taken for this one's.
  @State private var place: Place?
  /// What the download brings: the world maps and the terrain with the first map too (the core's, as on Wear OS).
  @State private var missingMapSize: Int64?
  /// Of the map a route by points lacks.
  @State private var draftMapName = ""

  var body: some View {
    let asked = Asked(card: kind.map { Shown(kind: $0, content: content(of: $0), panelWidth: panelWidth) },
                      isPlaceShown: isPlaceShown)
    let isLeaving = asked.card == nil
    Group {
      if let shown {
        Group {
          if case .missedStop = shown.kind {
            SkipStopCard(content: shown.content, isBesidePanel: shown.panelWidth != nil,
                         isMain: app.path.isEmpty && !isLeaving, share: share,
                         isLeaving: isLeaving) { onMain(shown.kind) }
          } else {
            MapCard(content: shown.content, id: shown.id, isBesidePanel: shown.panelWidth != nil,
                    isMain: app.path.isEmpty && !isLeaving && !isPanelMain(over: shown.kind), share: share,
                    isLeaving: isLeaving, onOpen: onOpen(shown.kind),
                    openHint: L([.phoneRoute, .draft].contains(shown.kind) ? "search_show_on_map" : "details")) { onMain(shown.kind) }
          }
        }
        .padding(.horizontal, shown.panelWidth == nil ? inset : 0)
        .padding(layoutDirection == .rightToLeft ? .trailing : .leading, shown.panelWidth ?? 0)
        .overMap(!isLeaving)
        .onGeometryChange(for: Place.self) {
          Place(kind: shown.kind, panelWidth: shown.panelWidth, top: $0.frame(in: .global).minY)
        } action: {
          place = $0
        }
      }
    }
    .onChange(of: isLeaving ? nil : askedPlace, initial: true) { _, place in app.map.askedStop = place }
    .onChange(of: navigator.isBuildingOnTheWay, initial: true) { _, isBuilding in
      app.map.isBuildingOnTheWay = isBuilding
    }
    .onChange(of: asked, initial: true, change)
    .onChange(of: kind == .step(.building), initial: true) { _, isBuilding in
      if isBuilding {
        AccessibilityNotification.Announcement(L("watch_route_calculating")).post()
      }
    }
    .task(id: app.missingMap?.nodeId) {
      missingMapSize = nil
      if let id = app.missingMap?.nodeId {
        missingMapSize = await app.shownSizes([id])[id]
      }
    }
    .task(id: draftMapId) {
      draftMapName = ""
      if let draftMapId {
        draftMapName = await downloader.map(id: draftMapId)?.name ?? draftMapId
      }
    }
  }

  private var draftMapId: String? {
    draft.card.flatMap { $0.details == .noMap ? $0.text : nil }
  }

  /// The stop the card asks about: the map shows it over the card.
  private var askedPlace: MapModel.AskedStop? {
    guard let place, let shown, place.kind == shown.kind, place.panelWidth == shown.panelWidth,
          let asked = navigator.askedStop, shown.kind == .missedStop(asked.stop.id) else { return nil }
    return MapModel.AskedStop(coordinate: asked.stop.coordinate, cardTop: place.top)
  }

  /// The one card that stays beside the usual panel for a whole outing.
  private func isPanelMain(over kind: MapCardKind) -> Bool {
    kind == .noMaps && panelWidth != nil
  }

  private func change(from old: Asked, to new: Asked) {
    if let card = new.card {
      let isNext = old.card != nil && old.card?.id != card.id && old.card?.panelWidth == card.panelWidth
      withAnimation(isNext && !reduceMotion ? .easeInOut(duration: 0.2) : nil) { shown = card }
      move(to: 1, atOnce: old.isPlaceShown || card.panelWidth != nil)
    } else if let shown {
      // Beside a panel its button is not in the plate, for a moment only; the panel of a way begun comes at once.
      move(to: 0, atOnce: new.isPlaceShown || (panelWidth ?? shown.panelWidth) != nil)
    }
  }

  private func move(to share: Double, atOnce: Bool) {
    guard share != self.share else { return }
    let isGoing = share == 0
    if atOnce || reduceMotion {
      self.share = share
      shown = isGoing ? nil : shown
      return
    }
    // As a dial's buttons out of its main one.
    withAnimation(.spring(duration: 0.3, bounce: 0.2)) {
      self.share = share
    } completion: {
      if isGoing, self.share == 0 {
        shown = nil
      }
    }
  }

  private func onOpen(_ kind: MapCardKind) -> (() -> Void)? {
    switch kind {
    case .point: app.takePicked
    case .draft: { app.showOnMap(draft.outline) }
    case .trail: { app.trailPreview.map { app.path = [.trail($0.trail)] } }
    case .step(.ready), .step(.starting): { app.path.append(.routeOverview) }
    case .step, .missedStop, .missingMap: nil
    case .way: { app.wayPreview.map { app.path = [.navigation($0.summary.id)] } }
    case .phoneRoute: app.showWholePhoneRoute
    case .noMaps: openMaps
    }
  }

  private func onMain(_ kind: MapCardKind) {
    switch kind {
    case .point: app.takePicked()
    case .draft: app.actOnDraft()
    case .trail: app.trailPreview.map { app.route(to: $0.trail) }
    case .step(.ready): navigator.start()
    case .step: app.path = [.search]
    case .missedStop: navigator.skipStop()
    case .way: app.followShownWay()
    case .phoneRoute: app.followPhoneRoute()
    case .missingMap: download()
    case .noMaps: openMaps()
    }
  }

  private func openMaps() {
    // During an outing the menu is not on the way back.
    app.path = navigator.activity == nil ? [.menu, .maps] : [.maps]
  }

  /// The same download set as its size, and the same free-space check, as the catalog's rows.
  private func download() {
    guard let node = app.missingMap else { return }
    Task {
      if let missing = await app.downloadIfFits([node]) {
        downloader.refuse([node.nodeId], missingBytes: missing)
      }
    }
  }

  private func content(of kind: MapCardKind) -> MapCardContent {
    switch kind {
    case .point: point
    case .draft: byPoints
    case .trail: trail
    case .step(let step): navigator.cardContent(of: step)
    case .missedStop: missedStop
    case .way: way
    case .phoneRoute: phoneRoute
    case .missingMap: missingMap
    case .noMaps:
      MapCardContent(title: .init(text: L("watch_no_maps"), spoken: L("downloader_no_downloaded_maps_title")),
                     details: .init(text: L("download_maps")), main: .goOn(systemImage: "map", label: L("watch_maps")))
    }
  }

  private var point: MapCardContent {
    let detail = pick.picked?.detail
    // Without the position the coordinates; the line is kept until the first answer.
    let spoken = app.map.myLocation == nil ? detail : detail.map { Spoken.named("placepage_distance", $0) }
    return MapCardContent(title: .init(text: AppModel.title(of: pick.picked)),
                          details: .init(text: detail ?? " ", spoken: spoken),
                          main: .goOn(systemImage: "checkmark", label: L("watch_pick_point")),
                          isKnown: pick.picked != nil)
  }

  private var byPoints: MapCardContent {
    guard let card = draft.card else { return MapCardContent(title: .init(text: "")) }
    let from = card.isLocating ? L("watch_gps_wait") : card.isFromUser ? L("watch_from_me") : nil
    let text = [from, card.text].compactMap(\.self).joined(separator: " • ")
    let details: MapCardContent.Line = switch card.details {
    case .noWay: .init(text: L("dialog_routing_unable_locate_route"), isError: true)
    case .noMap: .init(text: "\(L("watch_no_maps")) • \(draftMapName)")
    case .text: .init(text: text, spoken: text.signsInWords)
    default: .init(text: L("watch_tap_map"))
    }
    // The first point's are in its dial, over the card.
    let main: MapCardContent.Main? = switch card.button {
    case .search: .goOn(systemImage: "magnifyingglass", label: L("search"))
    case .accept: .goOn(systemImage: "checkmark", label: L("watch_pick_point"))
    case .build: .start(systemImage: RouteIcon.byPointsSymbol, label: L("watch_by_points"))
    case .remove: .remove(label: L("delete"))
    case .fromFirstPoint, .buildFromFirstPoint: .place(.routeFrom)
    default: nil
    }
    let isLength = card.title == .length
    let title = isLength ? card.length : String(format: L("watch_point_letter"), card.letter)
    return MapCardContent(title: .init(text: title, spoken: title.signsInWords), isNumber: isLength, details: details,
                          main: main, isMainEnabled: card.isEnabled)
  }

  private var trail: MapCardContent {
    let preview = app.trailPreview?.trail
    let elevation = app.previewElevation
    let meters = elevation?.distances.last?.doubleValue
    // The line is kept until the heights are read.
    let facts = meters.map { facts(meters: $0, ascent: elevation?.ascent) } ?? " "
    return MapCardContent(title: .init(text: preview?.name ?? ""), details: .init(text: facts),
                          main: app.trailAction.map { .place($0) })
  }

  private var missedStop: MapCardContent {
    let distance = navigator.askedStop.map { WatchDistance(value: $0.meters, unit: .meters).formatted } ?? ""
    let letter = navigator.askedStop.map { navigator.letter(of: $0.stop) } ?? ""
    return MapCardContent(title: .init(text: letter, spoken: "\(L("watch_stop")) \(letter)"),
                          details: .init(text: distance, spoken: Spoken.named("placepage_distance", distance)),
                          main: .goOn(systemImage: "forward.end.fill", label: navigator.skipLabel ?? ""))
  }

  private var way: MapCardContent {
    let preview = app.wayPreview
    let summary = preview?.summary
    return MapCardContent(title: .init(text: preview?.name ?? ""),
                          details: summary.map {
                            .init(text: facts(meters: $0.distanceMeters, ascent: $0.ascentMeters))
                          },
                          main: (preview?.followedType).map { .start($0) })
  }

  private func facts(meters: Double, ascent: Int?) -> String {
    [WatchDistance(value: meters, unit: .meters).formatted, ascent.map { "↗ " + Measurement.altitude($0) }]
      .compactMap(\.self).joined(separator: " • ")
  }

  /// As a route ready to start: chosen by its length.
  private var phoneRoute: MapCardContent {
    let state = phone.routeState
    let time = phone.details?.remainingTimeSeconds.map { Duration.seconds($0).formattedForRoute }
    let known = [state.destination, time].compactMap(\.self).filter { !$0.isEmpty }.joined(separator: " • ")
    return MapCardContent(title: .init(text: WatchDistance(value: state.polyline?.meters ?? 0, unit: .meters).formatted),
                          isNumber: true,
                          details: .init(text: known.isEmpty ? L("watch_route_from_iphone") : known),
                          main: .start(state.watchType))
  }

  private var missingMap: MapCardContent {
    guard let node = app.missingMap else { return MapCardContent(title: .init(text: "")) }
    let id = node.nodeId
    let size = (missingMapSize ?? node.sizeBytes).formatted(.byteCount(style: .file))
    var details = MapCardContent.Line(text: size)
    var main: MapCardContent.Main?
    // Not when the servers have no such file.
    if downloader.tap(on: id) == .download {
      main = .start(systemImage: "arrow.down",
                    label: L(downloader.states[id] == .failed ? "downloader_retry" : "downloader_download_map"))
    }
    switch downloader.coreState(of: id) {
    case .downloading:
      if case .downloading(let progress) = downloader.states[id] {
        details = .init(text: downloader.statusText(of: id))
        main = .progress(progress)
      }
    case .waiting:
      details = .init(text: downloader.statusText(of: id))
      main = .wait
    case .checking:
      main = .wait
    case .failed:
      // The button beside it retries.
      details = .init(text: downloader.statusText(of: id, tellsRetry: false), isError: true)
    default:
      break
    }
    return MapCardContent(title: .init(text: node.name), details: details, main: main)
  }
}

extension MapCardContent.Main {
  /// The guidance by this way of travel.
  static func start(_ type: WatchRouteType) -> Self {
    .start(systemImage: type.systemImage, label: L("p2p_start"))
  }
}
