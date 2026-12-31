import SwiftUI

/// The way to go, each step told by the one card at the bottom of the map, as RouteStep on Wear OS; the cross takes one
/// step back.
enum RouteStep: Hashable {
  /// An end of the route is asked for, while the other is chosen or from the route's overview: it is chosen on the map
  /// or found by the search.
  case ask(Navigator.PointKind)
  /// The finish is chosen: its route starts at the user, once the position is known.
  case locating
  case building
  case ready
  /// Go waits for a recent position.
  case starting
}

extension Navigator {
  /// Without the location access no position will come: only a start on the map helps.
  func step(canLocate: Bool) -> RouteStep? {
    if isBuilding {
      return .building
    }
    if phase == .preview, isWaitingForPosition {
      return .starting
    }
    if let wantedPoint {
      return waitingDestination != nil && wantedEnd == nil && canLocate ? .locating : .ask(wantedPoint)
    }
    return phase == .preview ? .ready : nil
  }

  /// Returns the round trip dropped, if it was one: the way back is to the others found with it.
  func goBack(from step: RouteStep) -> WatchLoop? {
    let loop = loop
    switch step {
    case .starting: cancelWaitingForPosition()
    case .ask where wantedEnd != nil: wantedEnd = nil
    case .building: cancelBuilding()
    case .ask, .locating, .ready: cancel()
    }
    return phase == .idle ? loop : nil
  }

  func cardContent(of step: RouteStep) -> MapCardContent {
    switch step {
    case .ask(let kind):
      let title = wantedEnd == .loopTowards ? "watch_loop_towards"
        : kind == .start ? "choose_start_location" : "choose_destination"
      return MapCardContent(title: .init(text: L(title)),
                            details: .init(text: L("watch_tap_map")),
                            main: .goOn(systemImage: "magnifyingglass", label: L("search")))
    case .locating:
      return MapCardContent(title: waitingLine, main: .wait)
    case .building:
      let name = askedName
      return MapCardContent(title: .init(text: L("watch_route_building"), spoken: L("watch_route_calculating")),
                            details: name.isEmpty ? nil : .init(text: name), main: .wait)
    case .starting:
      return MapCardContent(title: waitingLine, details: .init(text: shownLength), main: .wait)
    case .ready:
      let climb = elevation.flatMap { $0.ascent > 0 ? "↗ " + Measurement.altitude($0.ascent) : nil }
      let time = Duration.seconds(timeSeconds).formattedForRoute
      // The ruler only measures: neither a time nor a start.
      let type = destination?.type ?? preferredType
      return MapCardContent(title: .init(text: shownLength), isNumber: true,
                            details: type == .ruler ? nil
                              : .init(text: otherWays.line
                                ?? [climb, time].compactMap(\.self).joined(separator: " • ")),
                            main: type.isNavigable ? .start(type) : nil)
    }
  }

  private var waitingLine: MapCardContent.Line {
    .init(text: L("watch_gps_wait"), spoken: L("watch_waiting_for_gps"))
  }

  private var shownLength: String {
    WatchDistance(value: distanceMeters, unit: .meters).formatted
  }
}

/// Keeps the planned route among the tracks. That it is there is read from them: a track deleted or a route changed
/// brings "Save" back.
private struct SaveRouteRow: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var library: WatchLibrary
  let route: WatchPolyline
  /// Not observed: the lines are compared only when the route or the tracks change.
  let navigator: Navigator

  var body: some View {
    if library.hasTrack(along: route) {
      Label {
        MarqueeText(text: L("watch_saved"))
          .foregroundStyle(.secondary)
      } icon: {
        Image(systemName: "checkmark")
          .foregroundStyle(palette.good)
      }
      .labelStyle(.row)
      // Without the sign's own "Selected".
      .accessibilityElement(children: .ignore)
      .accessibilityLabel(L("watch_saved"))
    } else {
      Button {
        let name = navigator.nameToSave
        library.save(parts: [route], name: name.isEmpty ? Date.now.formatted(date: .long, time: .shortened) : name)
        WristTaps.play(.success)
      } label: {
        MarqueeLabel(L("save"), systemImage: "square.and.arrow.down")
      }
    }
  }
}

/// The route before the start, as the phone's route planning: the way of travel, time, length and heights,
/// the points from the start through the stops to the finish, and the start of the guidance.
struct RouteOverviewScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  /// Of its points the route may be made.
  @EnvironmentObject private var draft: RouteDraft

  /// Cancel, the phone's reverse, the way to the map and Go, round and small, in the list: nothing stays over the heights
  /// below. While the route is built all but Cancel stay, not usable: nothing moves under the finger. Once it is, the
  /// other ways take the place of Cancel, which is the cross of the map.
  private var actions: some View {
    HStack(spacing: 0) {
      let isBuilding = navigator.phase == .building
      if app.mayShowOtherWays {
        Button(action: app.showOtherWays) {
          Image(systemName: "arrow.triangle.branch")
        }
        .accessibilityLabel(L("watch_other_ways"))
      } else {
        Button {
          app.goBack(from: isBuilding ? .building : .ready)
        } label: {
          Image(systemName: "xmark")
        }
        .accessibilityLabel(L("cancel"))
      }
      if isBuilding || navigator.canReverse {
        Button {
          navigator.reverse()
        } label: {
          Image(systemName: "arrow.up.arrow.down")
        }
        .disabled(isBuilding)
        .accessibilityLabel(L("reverse_route"))
      }
      if navigator.phase == .preview || isBuilding {
        Button(action: app.showWholeRoute) {
          Image(systemName: "map")
        }
        .disabled(isBuilding)
        .accessibilityLabel(L("search_show_on_map"))
        startButton(isBuilding: isBuilding)
      }
    }
    .buttonStyle(RowCircleStyle())
    .frame(maxWidth: .infinity)
  }

  /// Go; pressed without a recent position, the wait in its place, a tap cancels it: the title tells what is waited
  /// for. Not of the ruler, which only measures.
  @ViewBuilder
  private func startButton(isBuilding: Bool) -> some View {
    let type = navigator.destination?.type ?? navigator.preferredType
    if navigator.isWaitingForPosition {
      Button(action: navigator.cancelWaitingForPosition) {
        ProgressView()
          .frame(width: 18, height: 18)
      }
      .accessibilityLabel(L("watch_waiting_for_gps"))
      .accessibilityHint(L("cancel"))
    } else if type.isNavigable {
      Button {
        app.path.removeAll()
        navigator.start()
      } label: {
        Image(systemName: type.systemImage)
      }
      .buttonStyle(RowCircleStyle(tint: palette.goodSurface))
      .disabled(isBuilding)
      .accessibilityLabel(L("p2p_start"))
      .mainAction(!isBuilding)
    }
  }

  var body: some View {
    List {
      Section {
        TypePicker(selected: navigator.destination?.type ?? navigator.preferredType) { navigator.setType($0) }
          .buttonsRow()
        // Lower than the usual row: with the buttons under it whole on 40 mm.
        summary
          .frame(minHeight: 44)
          .listRowInsets(EdgeInsets(top: 2, leading: 8, bottom: 2, trailing: 8))
        actions
          .buttonsRow()
        // As planning a hike: the finish after the sunset or in the dark, with the sunset's time. Under the buttons, to
        // leave them in sight; the arrival over them has its color.
        if navigator.phase == .preview, let warning = navigator.daylightWarning {
          Label(warning.text, systemImage: "sun.horizon.fill")
            .font(.footnote)
            .foregroundStyle(color(of: warning))
            // Lines of whole words, as RowText.
            .typesettingLanguage(.init(languageCode: .english))
        }
      }
      // A trail or a track entered at its nearest point, its start far: said, with the start offered instead (G3).
      if navigator.phase == .preview, navigator.entersAtNearest {
        Section {
          Label {
            MarqueeText(text: L("watch_from_nearest_point"))
          } icon: {
            Image(systemName: "point.topleft.down.to.point.bottomright.curvepath")
              .foregroundStyle(palette.good)
          }
          .labelStyle(.row)
          Button(row: L("watch_from_start")) { navigator.followFromStart() }
        }
      }
      // The way to a far start, before the route and not counted in it: in sight before the start, with the
      // choice whether the workout takes it in.
      if navigator.phase == .preview, navigator.approach != nil {
        Section {
          approachRow
          Toggle(isOn: $navigator.includesApproachInWorkout) {
            VStack(alignment: .leading, spacing: 1) {
              MarqueeText(text: L("watch_approach_in_workout"))
              RowHint(L("watch_approach_in_workout_hint"))
            }
          }
        }
      }
      // A track or a trail leaving the maps on the watch: before the start, which maps, to download them.
      if navigator.phase == .preview, let missing = navigator.missingMaps, !missing.blocksRoute {
        Section {
          Label {
            MarqueeText(text: L("watch_maps_missing_along"))
          } icon: {
            Image(systemName: "exclamationmark.triangle.fill")
              .foregroundStyle(palette.accent)
          }
          .labelStyle(.row)
        }
        MissingMapsSection(ids: missing.ids)
      }
      Section {
        points
      }
      if navigator.phase == .preview, let elevation = navigator.elevation {
        Section {
          ElevationView(elevation: elevation, type: navigator.destination?.type ?? navigator.preferredType)
        }
      }
      // As route planners show them: what the way goes along before the start.
      if navigator.phase == .preview, let composition = navigator.composition {
        Section(NSLocalizedString("type.psurface", tableName: "LocalizableTypes", comment: "")) {
          CompositionView(parts: RouteParts.surfaces(composition))
        }
        Section(L("watch_road_types")) {
          CompositionView(parts: RouteParts.ways(composition))
        }
      }
      if navigator.canBeSaved, let route = navigator.route {
        Section {
          SaveRouteRow(route: route, navigator: navigator)
        }
      }
    }
    .screenTitle(title)
    .onChange(of: navigator.phase) { _, phase in
      // Closed when the route is dropped, as after a failure without a start chosen.
      if phase == .idle, navigator.startPoint == nil, app.path.last == .routeOverview {
        app.path.removeAll()
      }
    }
  }

  private var title: String {
    if navigator.isWaitingForPosition {
      return L("watch_waiting_for_gps")
    }
    // Its finish is only the last of the points.
    return draft.card != nil ? L("watch_by_points") : navigator.destination?.name ?? L("p2p_from_here")
  }

  /// The approach: to the start, how far and how long, in its line's green.
  private var approachRow: some View {
    Label {
      VStack(alignment: .leading, spacing: 1) {
        MarqueeText(text: L("watch_to_start"))
        let way = WatchDistance(value: navigator.approachDistanceMeters, unit: .meters).formatted + " • "
          + Duration.seconds(navigator.approachTimeSeconds).formattedForRoute
        Text(way)
          .font(.footnote)
          .foregroundStyle(.secondary)
          .accessibilityLabel(way.signsInWords)
      }
    } icon: {
      Image(systemName: "point.topleft.down.to.point.bottomright.curvepath")
        .foregroundStyle(palette.good)
    }
    .labelStyle(.row)
  }

  private func color(of warning: DaylightWarning) -> Color {
    warning.isDark ? palette.danger : palette.accent
  }

  @ViewBuilder
  private var summary: some View {
    switch navigator.phase {
    case .building:
      HStack {
        ProgressView()
          .frame(width: 24)
        Text(L("watch_route_calculating"))
          .foregroundStyle(.secondary)
      }
    case .preview where navigator.destination?.type == .ruler:
      // As the phone's ruler: only how far, no time.
      Text(WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted)
        .font(.title3.weight(.semibold))
    case .preview, .navigating:
      VStack(alignment: .leading, spacing: 2) {
        let time = Duration.seconds(navigator.timeSeconds).formattedForRoute
        let length = WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted
        HStack(spacing: 4) {
          Text(time)
            .font(.title3.weight(.semibold))
          Text("• " + length)
            .foregroundStyle(.secondary)
        }
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        .told("\(time), \(length)")
        // The arrival after the approach too, with the user's rests; "+1" on the next day.
        let arrival = Date.now.addingTimeInterval(navigator.arrivalSeconds)
        let dayMark = Navigator.arrivalDayMark(arrival: arrival, now: .now)
        (Text(arrival, style: .time) + Text(dayMark)
          .font(.footnote)
          .foregroundStyle(.secondary))
          .foregroundStyle(navigator.daylightWarning.map(color(of:)) ?? palette.primaryText)
          .accessibilityLabel(Spoken.named("watch_arrival",
                                           arrival.formatted(date: .omitted, time: .shortened) + dayMark))
      }
    case .idle:
      // A start chosen, the finish not yet: it is chosen on the map, as on the phone.
      MarqueeLabel(L("choose_destination"), systemImage: "map")
        .foregroundStyle(.secondary)
    }
  }

  /// The list to choose the end from.
  private func open(_ end: WatchRouteEnd) {
    if navigator.canChooseEnds {
      app.path.append(.routeEnd(end))
    }
  }

  /// A row of the start or the finish, chosen by a tap. Its point is only of the plan: a swipe to the left shows its
  /// bin, which does not ask, as the "Delete" of its list; a full swipe does not press it.
  @ViewBuilder
  private func endRow(_ end: WatchRouteEnd, @ViewBuilder label: () -> some View) -> some View {
    if navigator.isFollowingTrack {
      label()
    } else {
      Button { open(end) } label: { label() }
        .swipeActions(allowsFullSwipe: false) {
          if navigator.hasPoint(of: end) {
            DeleteSwipeButton { app.removePoint(of: end) }
          }
        }
    }
  }

  /// As the phone's route points: the start, the stops in their order, the finish.
  @ViewBuilder
  private var points: some View {
    endRow(.start) {
      if let name = navigator.startPoint?.name {
        Label {
          MarqueeText(text: name)
        } icon: {
          PointLetter(letter: "A", isStart: true)
        }
        .labelStyle(.row)
      } else {
        MarqueeLabel(L("p2p_your_location"), systemImage: "location.fill")
      }
    }
    ForEach(Array(navigator.stops.enumerated()), id: \.element.id) { index, stop in
      StopRow(stop: stop, index: index)
    }
    if let destination = navigator.destination {
      endRow(.finish) {
        Label {
          MarqueeText(text: destination.name)
        } icon: {
          RouteIcon.finish.image(size: 20)
        }
        .labelStyle(.row)
      }
    } else {
      Button { open(.finish) } label: {
        MarqueeLabel(L("choose_destination"), systemImage: "flag.checkered")
          .foregroundStyle(.secondary)
      }
    }
    // As the phone's "Add destination" under its points: the next one goes after the finish.
    if navigator.canAppendDestination {
      Button { open(.next) } label: {
        Label {
          MarqueeText(text: L("route_add_destination"))
        } icon: {
          RouteIcon.addNext.image(size: 20)
        }
        .labelStyle(.row)
        .foregroundStyle(palette.action)
      }
    }
  }
}

/// A stop of the planned route: a tap offers to move it, as the phone's route points are dragged, or to remove it, and
/// so do the swipes. Only of the plan, it is not asked about.
private struct StopRow: View {
  let stop: Navigator.Stop
  let index: Int
  @EnvironmentObject private var navigator: Navigator
  @State private var isChoosing = false

  var body: some View {
    let row = Label {
      MarqueeText(text: stop.name)
    } icon: {
      PointLetter(letter: navigator.letter(ofStop: index))
    }
    .labelStyle(.row)
    if navigator.isFollowingTrack {
      row
    } else {
      Button { isChoosing = true } label: { row }
        .swipeActions(edge: .leading) {
          moves { title, image, offset in
            Button {
              navigator.moveStop(stop, by: offset)
            } label: {
              Label(title, systemImage: image)
            }
            .tint(.orange)
          }
        }
        .swipeActions(allowsFullSwipe: false) { DeleteSwipeButton { navigator.removeStop(stop) } }
        .confirmationDialog(stop.name, isPresented: $isChoosing, titleVisibility: .visible) {
          moves { title, _, offset in
            Button(title) { navigator.moveStop(stop, by: offset) }
          }
          Button(L("delete"), role: .destructive) { navigator.removeStop(stop) }
          Button(L("cancel"), role: .cancel) {}
        }
    }
  }

  /// Earlier and later on the way, without the one that has nowhere to go.
  @ViewBuilder
  private func moves(@ViewBuilder _ button: (String, String, Int) -> some View) -> some View {
    if index > 0 {
      button(L("watch_stop_earlier"), "arrow.up", -1)
    }
    if index < navigator.stops.count - 1 {
      button(L("watch_stop_later"), "arrow.down", 1)
    }
  }
}

/// The letter of a stop or of the start in a list, in the colors of its mark on the map.
struct PointLetter: View {
  let letter: String
  var isStart = false
  @Environment(\.palette) private var palette

  var body: some View {
    Text(letter)
      .font(.footnote.weight(.bold))
      .foregroundStyle(palette.stopLetter)
      .frame(width: 22, height: 22)
      .background(isStart ? palette.start : palette.stop, in: Circle())
  }
}

/// Where an end of the planned route, or the start of a round trip, is taken from: the user's place, the other end, the
/// map, the search or the marks; the core's rows (wearable::GetEndRows); the bin of the route's point there is.
struct RouteEndScreen: View {
  let end: WatchRouteEnd
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var model: MapModel

  var body: some View {
    List {
      ForEach(navigator.rows(of: end, canLocate: model.mayLocate), id: \.choice) { row in
        Button { app.choose(row, of: end) } label: {
          HStack {
            label(of: row)
            if row.isInUse {
              Spacer(minLength: 0)
              Image(systemName: "checkmark")
                .font(.footnote.weight(.semibold))
                .foregroundStyle(palette.good)
                .accessibilityHidden(true)
            }
          }
        }
        .accessibilityAddTraits(row.isInUse ? .isSelected : [])
      }
      if navigator.hasPoint(of: end) {
        Button { app.removePoint(of: end) } label: {
          MarqueeLabel(L("delete"), systemImage: "trash")
            .foregroundStyle(palette.danger)
        }
      }
    }
    .screenTitle(title)
    // Back from the search or the marks with nothing taken.
    .onAppear { navigator.wantedEnd = nil }
  }

  private var title: String {
    switch end {
    case .start, .loopStart: L("choose_start_location")
    case .next: L("route_add_destination")
    default: L("choose_destination")
    }
  }

  @ViewBuilder
  private func label(of row: WatchEndRow) -> some View {
    switch row.choice {
    case .myLocation: MarqueeLabel(L("p2p_your_location"), systemImage: "location.fill")
    case .otherEnd:
      Label {
        MarqueeText(text: row.name)
      } icon: {
        PointLetter(letter: row.letter, isStart: end != .start)
      }
      .labelStyle(.row)
    case .search: MarqueeLabel(L("search"), systemImage: "magnifyingglass")
    case .marks: MarqueeLabel(L("bookmarks"), systemImage: "bookmark")
    default: MarqueeLabel(L("choose_on_map"), systemImage: "map")
    }
  }
}

@MainActor
extension AppModel {
  func choose(_ row: WatchEndRow, of end: WatchRouteEnd) {
    switch row.choice {
    case .myLocation, .otherEnd:
      if !row.isInUse {
        navigator.setEnd(end, to: row.choice)
      }
      path = [end.isOfLoop ? .loop : .routeOverview]
    case .search:
      navigator.wantedEnd = end
      path.append(.search)
    case .marks:
      navigator.wantedEnd = end
      path.append(.bookmarks)
    default:
      chooseOnMap(end)
      // Without a finish it is asked for already: the cross ends that at once.
      if end == .finish, navigator.destination == nil {
        navigator.wantedEnd = nil
      }
    }
  }

  /// The next place chosen on the map is this end.
  func chooseOnMap(_ end: WatchRouteEnd) {
    navigator.wantedEnd = end
    path = []
  }

  /// Without the start chosen the route is from the user; without the finish there is none, its other points are left.
  func removePoint(of end: WatchRouteEnd) {
    if end == .start {
      navigator.setStart(nil)
      path = [.routeOverview]
    } else {
      path.removeAll()
      navigator.cancelWithoutFinish()
    }
  }

  /// What the place shown is taken for while an end of the route is wanted.
  var wantedAction: WatchPlaceAction? {
    guard let end = navigator.wantedEnd, navigator.canTakeWantedEnd else { return nil }
    return switch end {
    case .start, .loopStart: .routeFrom
    case .next: .addDestination
    default: .routeTo
    }
  }

  /// The place is the end wanted: of the route, or of a round trip, back to its settings.
  func takeWantedEnd(name: String, latitude: Double, longitude: Double) {
    guard let end = navigator.wantedEnd else { return }
    navigator.setEnd(end, to: .onMap, picked: WatchRoutePoint(name: name, coordinate: CLLocationCoordinate2D(
      latitude: latitude, longitude: longitude
    )))
    // The route is of the same points and one more.
    dropPreviews()
    closePlace()
    if end.isOfLoop {
      path = [.loop]
    }
  }
}

extension WatchRouteEnd {
  /// Of a round trip to look for, not of the planned route (wearable::IsOfLoop).
  var isOfLoop: Bool { self == .loopStart || self == .loopTowards }
}

/// A small circle of a row of buttons in a list, pressed all over its share of the row.
struct RowCircleStyle: ButtonStyle {
  @Environment(\.palette) private var palette
  @Environment(\.isEnabled) private var isEnabled
  var tint: Color?
  var sign: Color?

  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .font(.system(size: 15, weight: .semibold))
      .foregroundStyle(sign ?? palette.primaryText)
      .frame(width: 34, height: 34)
      .background(tint ?? palette.primaryText.opacity(0.16), in: Circle())
      .opacity(isEnabled ? configuration.isPressed ? 0.6 : 1 : 0.4)
      .padding(.top, 3)
      .frame(maxWidth: 48, minHeight: 44, alignment: .top)
      .contentShape(Rectangle())
  }
}

/// The ways of travel the watch routes, as the phone's tabs over its route planning.
struct TypePicker: View {
  @Environment(\.palette) private var palette
  /// The phone's on foot, by bicycle and the ruler, in its order.
  var types = [WatchRouteType.pedestrian, .bicycle, .ruler]
  let selected: WatchRouteType
  let action: (WatchRouteType) -> Void

  var body: some View {
    HStack(spacing: 4) {
      ForEach(types, id: \.self) { type in
        Button {
          action(type)
        } label: {
          // A target of 44 points on 40 mm too, its whole cell, not the symbol only (F20).
          Image(systemName: type.systemImage)
            .frame(maxWidth: .infinity, minHeight: 44)
            .foregroundStyle(type == selected ? palette.action : .secondary)
            .background(type == selected ? palette.primaryText.opacity(0.2) : Color.clear, in: Capsule())
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(type.title)
        .accessibilityAddTraits(type == selected ? .isSelected : [])
      }
    }
    .padding(3)
    .background(palette.primaryText.opacity(0.08), in: Capsule())
  }
}

/// The maps a route needs that are not on the watch, as the phone's dialog to download the maps along a route:
/// each with its size and progress, all downloaded at once; the route is built again when they are there.
struct MissingMapsScreen: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      Section {
        Text(L("routing_requires_all_map"))
          .font(.footnote)
          .listRowBackground(Color.clear)
      }
      if let ids = navigator.missingMaps?.ids {
        MissingMapsSection(ids: ids)
      }
      Section {
        Text(L("watch_route_after_download"))
          .font(.footnote)
          .foregroundStyle(.secondary)
          .listRowBackground(Color.clear)
      }
    }
    .screenTitle(L("watch_maps_needed"))
  }
}

/// Rows of maps to download with a button for all of them.
struct MissingMapsSection: View {
  @Environment(\.palette) private var palette
  let ids: [String]
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var downloader: MapDownloader
  @State private var nodes: [WatchCatalogNode]?

  var body: some View {
    Section {
      if let nodes {
        // Those that arrived go: the route is built again once none is left.
        let shown = nodes.filter { ids.contains($0.nodeId) }
        ForEach(shown, id: \.nodeId) { node in
          MapDownloadRow(node: node)
        }
        if shown.contains(where: { downloader.states[$0.nodeId] == nil || downloader.states[$0.nodeId] == .failed }) {
          Button {
            // The same download set and free-space check as the catalog's and the first map's card.
            Task {
              if let missing = await app.downloadIfFits(shown) {
                downloader.refuse(shown.map(\.nodeId), missingBytes: missing)
              }
            }
          } label: {
            MarqueeLabel(L("downloader_download_all_button"), systemImage: "arrow.down.circle.fill")
          }
          .tint(palette.good)
        }
      } else {
        // A section's own modifiers are not run: the loading is the row's.
        ProgressView()
          .task {
            var found = [WatchCatalogNode]()
            for id in ids {
              if let node = await downloader.map(id: id) {
                found.append(node)
              }
            }
            nodes = found
          }
      }
    }
  }
}

/// A map: its name and size, its progress while it downloads, why it failed; a tap downloads it, also again, as on
/// Wear OS.
struct MapDownloadRow: View {
  let node: WatchCatalogNode
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var downloader: MapDownloader

  var body: some View {
    Button {
      // One going on is cancelled in Maps.
      if !downloader.isActive(node.nodeId) {
        downloader.perform(downloader.tap(on: node.nodeId), on: .init(id: node.nodeId, name: node.name), app: app)
      }
    } label: {
      VStack(alignment: .leading, spacing: 2) {
        MarqueeText(text: node.name)
        DownloadLine(id: node.nodeId, sizeBytes: node.sizeBytes)
          .font(.footnote)
      }
    }
  }
}

/// A share of a route: what it is, in its color, and its meters.
struct RoutePart: Identifiable {
  let id: Int
  let name: String
  let color: Color
  let meters: Double
}

enum RouteParts {
  /// The map's surface classes, from the smooth to the rough.
  static func surfaces(_ composition: WatchRouteComposition) -> [RoutePart] {
    let names = ["watch_surface_paved_good", "watch_surface_paved_bad", "watch_surface_unpaved_good",
                 "watch_surface_unpaved_bad"]
    let colors: [Color] = [.gray, .yellow, .orange, .brown]
    return parts(composition.surfaceMeters, names: names.map(L), colors: colors)
  }

  /// The kinds of ways, by the map's names of their types.
  static func ways(_ composition: WatchRouteComposition) -> [RoutePart] {
    let types = ["tertiary", "residential", "footway", "cycleway", "track", "path"]
    let names = types.map { NSLocalizedString("type.highway.\($0)", tableName: "LocalizableTypes", comment: "") }
      + [L("watch_way_other")]
    let colors: [Color] = [.red, .white, .pink, .purple, .brown, .green, .gray]
    return parts(composition.wayMeters, names: names, colors: colors)
  }

  /// The largest first; shares under a percent are left out.
  private static func parts(_ meters: [NSNumber], names: [String], colors: [Color]) -> [RoutePart] {
    let total = meters.reduce(0) { $0 + $1.doubleValue }
    guard total > 0 else { return [] }
    return meters.enumerated()
      .filter { $0.element.doubleValue / total >= 0.01 && $0.offset < names.count }
      .map { RoutePart(id: $0.offset, name: names[$0.offset], color: colors[$0.offset], meters: $0.element.doubleValue) }
      .sorted { $0.meters > $1.meters }
  }
}

/// The shares of a route in one bar, and under it each with its percent and length, as route planners
/// show the surfaces and the kinds of ways.
struct CompositionView: View {
  let parts: [RoutePart]

  var body: some View {
    let total = max(parts.reduce(0) { $0 + $1.meters }, 1)
    VStack(alignment: .leading, spacing: 6) {
      GeometryReader { geometry in
        HStack(spacing: 1.5) {
          ForEach(parts) { part in
            part.color
              .frame(width: max((geometry.size.width - 1.5 * Double(parts.count - 1)) * part.meters / total, 2))
          }
        }
        .clipShape(Capsule())
      }
      .frame(height: 8)
      // Off the card's edge, as the charts.
      .padding(.vertical, 4)
      // One line each: the lengths too where every name has room beside them, else the shares alone.
      ViewThatFits(in: .horizontal) {
        rows(total: total, withLength: true)
        rows(total: total, withLength: false)
      }
    }
  }

  private func rows(total: Double, withLength: Bool) -> some View {
    VStack(spacing: 6) {
      ForEach(parts) { part in
        HStack(spacing: 4) {
          Circle()
            .fill(part.color)
            .frame(width: 8, height: 8)
          if withLength {
            Text(part.name)
              .lineLimit(1)
            Spacer(minLength: 0)
          } else {
            // Runs where even so it does not fit.
            MarqueeText(text: part.name)
          }
          Group {
            Text((part.meters / total).formatted(.percent.precision(.fractionLength(0))))
            if withLength {
              Text(WatchDistance(value: part.meters, unit: .meters).formatted)
                .foregroundStyle(.secondary)
                .frame(minWidth: 44, alignment: .trailing)
            }
          }
          .monospacedDigit()
          .fixedSize()
        }
      }
    }
    .font(.caption2)
  }
}
