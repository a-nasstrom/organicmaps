import SwiftUI

/// The way to go, each step told by the one card at the bottom of the map, as RouteStep on Wear OS; the cross takes one
/// step back.
enum RouteStep: Equatable {
  /// An end of the route is asked for, while the other is chosen or while points are added after the finish: it is
  /// chosen on the map or found by the search.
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
    if phase == .building {
      return .building
    }
    if phase == .preview, isWaitingForPosition {
      return .starting
    }
    if let wantedPoint {
      return wantedPoint == .start && canLocate ? .locating : .ask(wantedPoint)
    }
    return phase == .preview ? .ready : nil
  }

  func goBack(from step: RouteStep) {
    switch step {
    case .starting: cancelWaitingForPosition()
    case .ask where isAppending: isAppending = false
    case .ask, .locating, .building, .ready: cancel()
    }
  }
}

/// The card of a step of the way to go, over the map without one too: it grows out of its button and goes back into it.
struct RouteCard: View {
  /// What else is at the bottom of the map.
  enum Other: Equatable {
    /// The same plate in the same place: the one becomes the other.
    case place
    case card
  }

  private struct Shown: Equatable {
    let step: RouteStep
    let content: MapCardContent
    /// The panel beside, nil without it.
    let panelWidth: CGFloat?
  }

  private struct Asked: Equatable {
    let card: Shown?
    let other: Other?
  }

  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @Environment(\.layoutDirection) private var layoutDirection
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  let step: RouteStep?
  let other: Other?
  let panelWidth: CGFloat?
  /// From the screen's sides without a panel.
  let inset: CGFloat

  /// On the screen: the last one while it goes.
  @State private var shown: Shown?
  @State private var share = 0.0

  var body: some View {
    let asked = Asked(card: step.map { Shown(step: $0, content: content(of: $0), panelWidth: panelWidth) }, other: other)
    let isLeaving = asked.card == nil
    Group {
      if let shown {
        MapCard(content: shown.content, isBesidePanel: shown.panelWidth != nil, isMain: app.path.isEmpty && !isLeaving,
                share: share, isLeaving: isLeaving, onOpen: onOpen(at: shown.step)) { onMain(at: shown.step) }
          .padding(.horizontal, shown.panelWidth == nil ? inset : 0)
          .padding(layoutDirection == .rightToLeft ? .trailing : .leading, shown.panelWidth ?? 0)
          .overMap(!isLeaving)
      }
    }
    .onChange(of: asked, initial: true, change)
    .onChange(of: step == .building, initial: true) { _, isBuilding in
      if isBuilding {
        AccessibilityNotification.Announcement(L("watch_route_calculating")).post()
      }
    }
  }

  private func change(from old: Asked, to new: Asked) {
    if let card = new.card {
      // From one step to the next the words and the button cross-fade.
      let isNext = old.card != nil && old.card?.panelWidth == card.panelWidth
      withAnimation(isNext && !reduceMotion ? .easeInOut(duration: 0.2) : nil) { shown = card }
      move(to: 1, atOnce: old.other == .place || card.panelWidth != nil)
    } else if let shown {
      // Beside a panel its button is not in the plate, for a moment only; the panel of a way begun comes at once.
      move(to: 0, atOnce: new.other != nil || (panelWidth ?? shown.panelWidth) != nil)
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

  private func onOpen(at step: RouteStep) -> (() -> Void)? {
    step == .ready || step == .starting ? { app.path.append(.routeOverview) } : nil
  }

  private func onMain(at step: RouteStep) {
    if step == .ready {
      navigator.start()
    } else {
      app.path = [.search]
    }
  }

  private func content(of step: RouteStep) -> MapCardContent {
    switch step {
    case .ask(let kind):
      return MapCardContent(title: .init(text: L(kind == .start ? "choose_start_location" : "choose_destination")),
                            details: .init(text: L("watch_tap_map")),
                            main: .goOn(systemImage: "magnifyingglass", label: L("search")))
    case .locating:
      return MapCardContent(title: waiting, main: .wait)
    case .building:
      let name = navigator.destination?.name ?? ""
      return MapCardContent(title: .init(text: L("watch_route_building"), spoken: L("watch_route_calculating")),
                            details: name.isEmpty ? nil : .init(text: name), main: .wait)
    case .starting:
      return MapCardContent(title: waiting, details: .init(text: length), main: .wait)
    case .ready:
      let climb = navigator.elevation.flatMap { $0.ascent > 0 ? "↗ " + Measurement.altitude($0.ascent) : nil }
      let time = Duration.seconds(navigator.timeSeconds).formattedForRoute
      // The ruler only measures: neither a time nor a start.
      let type = navigator.destination?.type ?? navigator.preferredType
      return MapCardContent(title: .init(text: length), isNumber: true,
                            details: type == .ruler ? nil
                              : .init(text: [climb, time].compactMap { $0 }.joined(separator: " · ")),
                            main: type.isNavigable ? .start(systemImage: type.systemImage) : nil)
    }
  }

  private var waiting: MapCardContent.Line {
    .init(text: L("watch_gps_wait"), spoken: L("watch_waiting_for_gps"))
  }

  private var length: String {
    WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted
  }
}

/// The route before the start, as the phone's route planning: the way of travel, time, length and heights,
/// the points from the start through the stops to the finish, and the start of the guidance.
struct RouteOverviewScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  /// Go pressed without a recent position: the wait in Go's place, a tap cancels it.
  private var positionWait: some View {
    Button(action: navigator.cancelWaitingForPosition) {
      HStack(spacing: 8) {
        ProgressView()
          .frame(width: 20, height: 20)
        VStack(alignment: .leading, spacing: 1) {
          MarqueeText(text: L("watch_waiting_for_gps"))
          Text(L("cancel"))
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
    }
  }

  var body: some View {
    List {
      Section {
        TypePicker(selected: navigator.destination?.type ?? navigator.preferredType) { navigator.setType($0) }
          .buttonsRow()
      }
      Section {
        summary
      }
      // Under the time and the length, as the phone's button under its route planning: named, so it is not
      // taken for a mark, and over none of the list. What may be chosen before it follows, one swipe away.
      // While the route is built anew (from the trail's start) it stays, not usable: gone, it brought Cancel under
      // the finger.
      let isBuilding = navigator.phase == .building
      if navigator.phase == .preview || isBuilding, navigator.destination?.type.isNavigable ?? true {
        Section {
          if navigator.isWaitingForPosition {
            positionWait
          } else {
            Button {
              app.path.removeAll()
              navigator.start()
            } label: {
              MarqueeLabel(L("p2p_start"),
                           systemImage: (navigator.destination?.type ?? navigator.preferredType).systemImage)
                .frame(maxWidth: .infinity)
            }
            .foregroundStyle(palette.fillText)
            .listRowBackground(Capsule().fill(palette.good).opacity(isBuilding ? 0.4 : 1))
            .disabled(isBuilding)
            .mainAction(!isBuilding)
          }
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
      Section {
        // As the phone's reverse button.
        if navigator.canReverse || navigator.canSwap {
          Button {
            // A loop starts and ends at one point: it goes round the other way rather than swap them.
            navigator.canReverse ? navigator.reverse() : navigator.swapStartAndFinish()
          } label: {
            MarqueeLabel(L("reverse_route"), systemImage: "arrow.up.arrow.down")
          }
        }
        Button(row: L("cancel"), role: .cancel) {
          app.path.removeAll()
          navigator.cancel()
        }
      }
    }
    .screenTitle(navigator.destination?.name ?? L("p2p_from_here"))
    .onChange(of: navigator.phase) { _, phase in
      // Closed when the route is dropped, as after a failure without a start chosen.
      if phase == .idle, navigator.startPoint == nil, app.path.last == .routeOverview {
        app.path.removeAll()
      }
    }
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
          .accessibilityLabel(Spoken.named("watch_arrival",
                                           arrival.formatted(date: .omitted, time: .shortened) + dayMark))
        // As planning a hike: the finish after the sunset or in the dark, with the sunset's time.
        if let warning = navigator.daylightWarning {
          Label(warning.text, systemImage: "sun.horizon.fill")
            .font(.footnote)
            .foregroundStyle(warning.isDark ? palette.danger : palette.accent)
            // Lines of whole words, as RowText.
            .typesettingLanguage(.init(languageCode: .english))
        }
      }
    case .idle:
      // A start chosen, the finish not yet: it is chosen on the map, as on the phone.
      MarqueeLabel(L("choose_destination"), systemImage: "map")
        .foregroundStyle(.secondary)
    }
  }

  /// As the phone's route points: the start, the stops in their order, the finish; each but the user's
  /// position removed with its button.
  @ViewBuilder
  private var points: some View {
    HStack {
      if let name = navigator.startPoint?.name {
        MarqueeLabel(name, systemImage: "a.circle.fill")
      } else {
        MarqueeLabel(L("p2p_your_location"), systemImage: "location.fill")
      }
      if navigator.startPoint != nil {
        Spacer(minLength: 0)
        removeButton { navigator.setStart(nil) }
      }
    }
    ForEach(Array(navigator.stops.enumerated()), id: \.element.id) { index, stop in
      HStack {
        Label {
          MarqueeText(text: stop.name)
        } icon: {
          Text(Navigator.letter(ofStop: index))
            .font(.footnote.weight(.bold))
            .frame(width: 22, height: 22)
            .background(.orange, in: Circle())
        }
        .labelStyle(.row)
        Spacer(minLength: 0)
        removeButton { navigator.removeStop(stop) }
      }
      // Earlier or later on the way, as the phone's route points are dragged.
      .swipeActions(edge: .leading) {
        if index > 0 {
          Button {
            navigator.moveStop(stop, by: -1)
          } label: {
            Label(L("watch_stop_earlier"), systemImage: "arrow.up")
          }
          .tint(.orange)
        }
        if index < navigator.stops.count - 1 {
          Button {
            navigator.moveStop(stop, by: 1)
          } label: {
            Label(L("watch_stop_later"), systemImage: "arrow.down")
          }
          .tint(.orange)
        }
      }
    }
    if let destination = navigator.destination {
      HStack {
        Label {
          MarqueeText(text: destination.name)
        } icon: {
          RouteIcon.finish.image(size: 20)
        }
        .labelStyle(.row)
        Spacer(minLength: 0)
        removeButton {
          app.path.removeAll()
          navigator.cancel()
        }
      }
    } else {
      Button {
        // The finish is chosen on the map.
        app.path.removeAll()
      } label: {
        MarqueeLabel(L("choose_destination"), systemImage: "flag.checkered")
          .foregroundStyle(.secondary)
      }
    }
    // As the phone's "Add destination" under its points: the next points are chosen on the map or found,
    // each after the finish.
    if navigator.canAppendDestination {
      Button {
        navigator.isAppending = true
        app.path.removeAll()
      } label: {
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

  /// A red bin, as every removal in the app.
  private func removeButton(_ action: @escaping () -> Void) -> some View {
    Button(action: action) {
      Image(systemName: "trash")
        .font(.footnote)
        .foregroundStyle(palette.danger)
    }
    .buttonStyle(.touchTarget(top: 14, leading: 22, bottom: 14, trailing: 8))
    .accessibilityLabel(L("delete"))
  }
}

/// The ways of travel the watch routes, as the phone's tabs over its route planning.
struct TypePicker: View {
  @Environment(\.palette) private var palette
  let selected: WatchRouteType
  let action: (WatchRouteType) -> Void

  var body: some View {
    HStack(spacing: 4) {
      // The phone's on foot, by bicycle and the ruler, in its order.
      ForEach([WatchRouteType.pedestrian, .bicycle, .ruler], id: \.self) { type in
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
        DownloadLine(id: node.nodeId, sizeBytes: node.sizeBytes, tellsRetry: true)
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
