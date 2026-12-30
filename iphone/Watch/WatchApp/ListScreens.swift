import CoreLocation
import SwiftUI

struct MenuScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var downloader: MapDownloader
  /// As the phone's badge of the downloader: maps or terrain to update.
  @State private var hasUpdates = false

  /// Stop what goes on: a recording, a navigation; a route not started yet is only dropped.
  private var stopKey: String {
    // One word for all that runs; the question after it says what stops.
    navigator.activity == nil ? "watch_cancel_route" : "navigation_stop_button"
  }

  /// The core's entries in its order, the same as on Wear OS (wearable::screen::GetMenu).
  private var entries: [WatchMenuEntry] {
    WatchLists.menu(isActive: navigator.phase != .idle || navigator.activity != nil,
                    hasPhoneRoute: phone.routeState.polyline != nil,
                    isPhoneGuiding: app.isPhoneGuiding,
                    isRecording: navigator.activity != nil,
                    hasPosition: app.myLocationShareURL != nil,
                    hasDirection: app.hasDirection)
      .compactMap { WatchMenuEntry(rawValue: $0.intValue) }
  }

  var body: some View {
    List {
      ForEach(RowGroup.groups(of: entries, isHeader: { title(of: $0) != nil })) { group in
        if let title = group.header.flatMap(title(of:)) {
          Section(title) { rows(group) }
        } else {
          rows(group)
        }
      }
    }
    .screenTitle("Organic Maps")
    .task(id: [downloader.states.count, library.maps.count, model.terrainChanges]) {
      hasUpdates = await !app.mapUpdates().isEmpty
    }
  }

  private func rows(_ group: RowGroup<WatchMenuEntry>) -> some View {
    ForEach(group.rows, id: \.self) { entry($0) }
  }

  /// Nil for a row that is no group's header.
  private func title(of header: WatchMenuEntry) -> String? {
    switch header {
    case .startGroup: L("watch_menu_start")
    case .placeGroup: L("watch_route_to_place")
    case .moreGroup: L("watch_menu_more")
    default: nil
    }
  }

  @ViewBuilder private func entry(_ entry: WatchMenuEntry) -> some View {
    switch entry {
    case .stop:
      StopNavigationButton { ask in
        Button(role: .destructive, action: ask) {
          MarqueeLabel(L(stopKey), systemImage: "xmark.circle", below: navigator.destination?.name)
        }
      }
    case .phoneRoute:
      Button(action: app.showPhoneRoute) {
        MarqueeLabel(L("watch_route_from_iphone"), systemImage: "point.topleft.down.to.point.bottomright.curvepath",
                     below: phone.details?.remainingDistance?.formatted)
      }
    case .goOnWithWatch:
      Button(action: app.goOnWithWatch) {
        MarqueeLabel(L("watch_go_on_with_watch"), systemImage: phone.routeState.watchType.systemImage)
      }
    case .stopPhone:
      StopPhoneButton { ask in
        Button(role: .destructive, action: ask) {
          MarqueeLabel(L("navigation_stop_button"), systemImage: "xmark.circle", below: L("watch_route_from_iphone"))
        }
      }
    case .clearDirection:
      Button(action: app.clearDirection) {
        MarqueeLabel(L("watch_clear_direction"), systemImage: "line.diagonal.arrow")
      }
    case .record:
      NavigationLink(value: Screen.startWorkout) {
        MarqueeLabel(L("start_track_recording"), systemImage: "record.circle")
      }
    case .roundTrip:
      NavigationLink(value: Screen.loop) {
        MarqueeLabel(L("watch_loop_title"), systemImage: "arrow.triangle.capsulepath")
      }
    case .search:
      NavigationLink(value: Screen.search) {
        MarqueeLabel(L("search"), systemImage: "magnifyingglass")
      }
    case .pickPoint:
      Button(action: app.startPicking) {
        MarqueeLabel(L("core_placepage_unknown_place"), systemImage: "mappin.and.ellipse")
      }
    case .bookmarks:
      NavigationLink(value: Screen.bookmarks) {
        MarqueeLabel(L("bookmarks_and_tracks"), systemImage: "bookmark")
      }
    case .trails:
      NavigationLink(value: Screen.trails) {
        MarqueeLabel(L("watch_trails_nearby"), systemImage: "figure.hiking")
      }
    case .history:
      NavigationLink(value: Screen.navigations) {
        MarqueeLabel(L("history"), systemImage: "figure.walk.motion")
      }
    case .maps:
      NavigationLink(value: Screen.maps) {
        HStack {
          MarqueeLabel(L("watch_maps"), systemImage: "map")
          if hasUpdates {
            Spacer()
            Circle()
              .fill(palette.danger)
              .frame(width: 8, height: 8)
          }
        }
      }
    case .layers:
      NavigationLink(value: Screen.layers) {
        MarqueeLabel(L("layers_title"), systemImage: "square.3.layers.3d")
      }
    case .shareLocation:
      if let url = app.myLocationShareURL {
        ShareLink(item: url, subject: Text(L("share_my_position")), message: Text(L("share_my_position"))) {
          MarqueeLabel(L("share_my_location"), systemImage: "location")
        }
      }
    case .settings:
      NavigationLink(value: Screen.settings) {
        MarqueeLabel(L("settings"), systemImage: "gearshape")
      }
    @unknown default:
      EmptyView()
    }
  }
}

/// The core's flat list as sections: each header with the rows after it; without one what is above the first.
struct RowGroup<Row: Hashable>: Identifiable {
  let header: Row?
  var rows: [Row] = []

  var id: Row? { header }

  static func groups(of list: [Row], isHeader: (Row) -> Bool) -> [RowGroup] {
    var groups: [RowGroup] = []
    for row in list {
      if isHeader(row) {
        groups.append(RowGroup(header: row))
      } else if groups.isEmpty {
        groups.append(RowGroup(header: nil, rows: [row]))
      } else {
        groups[groups.count - 1].rows.append(row)
      }
    }
    return groups
  }
}

/// As the phone's "Map Styles and Layers": the outdoors style, light or dark, and the trails.
struct LayersScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var downloader: MapDownloader
  /// Terrain the maps on the watch lack, downloaded with their update.
  @State private var updates = AppModel.MapUpdates()

  var body: some View {
    List {
      Section {
        // The phone's, in its order, without the subway: of no use on a hike or a ride.
        Toggle(row: L("button_layer_outdoor"), isOn: $model.isOutdoors)
        Toggle(row: L("watch_terrain"), isOn: $model.showsTerrain)
        if model.showsTerrain {
          TerrainProgress(missing: !updates.terrain.isEmpty)
        }
        Toggle(row: L("button_layer_hiking"), isOn: $model.showsHikingTrails)
        Toggle(row: L("button_layer_cycling"), isOn: $model.showsCyclingTrails)
      }
    }
    .screenTitle(L("layers_title"))
    .task(id: [model.showsTerrain ? 1 : 0, downloader.states.count, library.maps.count, model.terrainChanges]) {
      updates = model.showsTerrain ? await app.mapUpdates() : AppModel.MapUpdates()
    }
  }
}

/// The terrain being downloaded with the maps, as on the phone; when some is missing, the maps to update.
private struct TerrainProgress: View {
  let missing: Bool
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var downloader: MapDownloader

  var body: some View {
    let downloading = downloader.states.keys.filter { $0.hasPrefix(MapDownloader.terrainPrefix) }.sorted()
    ForEach(downloading, id: \.self) { id in
      DownloadingRow(id: id, name: library.name(of: id))
    }
    if downloading.isEmpty, missing {
      NavigationLink(value: Screen.maps) {
        MarqueeLabel(L("downloader_update_maps"), systemImage: "arrow.triangle.2.circlepath")
      }
    }
  }
}

extension MapModel.Appearance {
  var title: String {
    switch self {
    case .auto: L("auto")
    case .light: L("pref_appearance_light")
    case .dark: L("pref_appearance_dark")
    // Names, the same in every language.
    case .neonBlue: "Neon Blue"
    case .roadster: "Roadster"
    }
  }
}

struct MapsScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var downloader: MapDownloader
  @EnvironmentObject private var model: MapModel
  @State private var updates = AppModel.MapUpdates()
  /// What the last "Update All" started: its row stays while they download, so that the rows under the finger
  /// do not move.
  @State private var updating: Set<String> = []
  /// The bytes to free when "Update All" did not fit.
  @State private var refused: Int64?
  /// The maps of the catalog among those on the watch.
  @State private var knownMaps: Set<String> = []
  /// The maps looked up in the catalog: whether the catalog has another one is not known yet.
  @State private var checkedMaps: Set<String> = []
  /// The catalog's names of the maps listed, once looked up.
  @State private var names: [String: String] = [:]

  private var isUpdating: Bool {
    updating.contains(where: downloader.isActive)
  }

  /// Those with rows of their own: the maps on the watch download in theirs.
  private var downloads: [String] {
    let listed = Set(library.countryMaps.map(\.id))
    return downloader.states.keys.filter { !listed.contains($0) }.sorted()
  }

  var body: some View {
    let downloads = downloads
    List {
      // As the phone's downloader: the outdated maps and the missing terrain at once, with their size. Without a
      // country map there is nothing to update: the world maps come with the first one.
      if WatchMapsCatalog.offersUpdateAll(countryMaps: !library.countryMaps.isEmpty, updates: !updates.isEmpty,
                                          updating: isUpdating) {
        Section {
          Button {
            let updates = updates
            updating = Set(updates.maps + updates.terrain.map(MapDownloader.terrainId))
            refused = nil
            Task { refused = await app.downloadIfFits(updates.maps + updates.terrain.map(MapDownloader.terrainId)) }
          } label: {
            HStack {
              VStack(alignment: .leading) {
                MarqueeText(text: L("downloader_update_all_button"))
                MarqueeText(text: updateAllStatus)
                  .font(.footnote)
                  .foregroundStyle(refused == nil ? Color.secondary : palette.danger)
              }
              Spacer()
              Image(systemName: "arrow.triangle.2.circlepath")
            }
          }
          .tint(palette.good)
          .disabled(updates.isEmpty)
        }
      }
      if !downloads.isEmpty {
        Section(L("downloader_downloading")) {
          ForEach(downloads, id: \.self) { id in
            // The catalog's first: a name is kept only of a map started from its row, in the language of then.
            DownloadingRow(id: id, name: names[id] ?? library.name(of: id))
          }
        }
      }
      Section(L("watch_on_watch")) {
        if library.countryMaps.isEmpty {
          Text(L("downloader_no_downloaded_maps_title"))
            .foregroundStyle(.secondary)
        }
        // As the phone's downloader, without the world maps.
        ForEach(library.countryMaps) { map in
          LocalMapRow(map: map, name: map.name == map.id ? names[map.id] ?? map.name : map.name,
                      known: !checkedMaps.contains(map.id) ? .notYet : knownMaps.contains(map.id) ? .yes : .no)
        }
      }
      Section {
        NavigationLink(value: Screen.download(nil)) {
          MarqueeLabel(L("download"), systemImage: "arrow.down.circle")
        }
        NavigationLink(value: Screen.phoneMaps) {
          MarqueeLabel(L("watch_from_iphone"), systemImage: "iphone")
        }
      }
    }
    .screenTitle(L("watch_maps"))
    .task(id: [downloader.states.count, library.maps.count, model.terrainChanges, app.mapVersions.count]) {
      let updates = await app.mapUpdates()
      // A later look has started: this one is older.
      guard !Task.isCancelled else { return }
      self.updates = updates
    }
    .task(id: [library.maps.count, app.mapVersions.count]) {
      let ids = library.countryMaps.map(\.id)
      let known = await downloader.knownMaps(ids)
      let names = await downloader.names(of: ids)
      guard !Task.isCancelled else { return }
      knownMaps = known
      checkedMaps = Set(ids)
      self.names.merge(names) { $1 }
    }
    .task(id: downloads) {
      // A terrain block is not of the catalog's maps: the library names it.
      let names = await downloader.names(of: downloads.filter { !$0.hasPrefix(MapDownloader.terrainPrefix) })
      self.names.merge(names) { $1 }
    }
  }

  private var updateAllStatus: String {
    if let refused {
      return MapDownloader.Failure(reason: .noSpace, missingBytes: refused).text
    }
    // While its downloads go on: "Downloading…", not the section's "Downloading:".
    return updates.isEmpty ? L("downloading") : updates.sizeBytes.formatted(.byteCount(style: .file))
  }
}

/// A map on the watch in one row whose lines run along rather than break: its name, then its size, its state or
/// its download. The core decides what it shows and what a tap does, as on Wear OS: a damaged map downloaded again
/// (its file stays until the new one replaces it), an outdated one updated, its download cancelled or retried, a
/// stored map or a damaged file the catalog does not know offered to delete.
private struct LocalMapRow: View {
  @Environment(\.palette) private var palette
  let map: WatchLibrary.LocalMap
  let name: String
  let known: CatalogKnows
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var downloader: MapDownloader
  @State private var isDeleting = false

  var body: some View {
    let download = downloader.states[map.id]
    let failure = downloader.failures[map.id]?.reason ?? .none
    let isDamaged = app.isDamaged(map.id), isOutdated = app.isOutdated(map.id)
    let status = WatchMapsCatalog.localMapRow(damaged: isDamaged, known: known, outdated: isOutdated,
                                              download: downloader.coreState(of: map.id))
    let tap = WatchMapsCatalog.localMapTap(damaged: isDamaged, known: known, outdated: isOutdated,
                                           download: downloader.coreState(of: map.id), failure: failure)
    Button {
      if tap == .askDelete {
        isDeleting = true
      } else {
        downloader.perform(tap, on: .init(id: map.id, name: name), app: app)
      }
    } label: {
      HStack {
        VStack(alignment: .leading) {
          MarqueeText(text: name)
          MarqueeText(text: subtitle(status, tap: tap))
            .font(.footnote)
            .foregroundStyle([.damaged, .damagedUnknown, .failed].contains(status) ? palette.danger : .secondary)
        }
        Spacer()
        switch status {
        case .damaged, .damagedUnknown:
          Image(systemName: "exclamationmark.triangle").foregroundStyle(palette.danger)
        case .outdated:
          Image(systemName: "arrow.triangle.2.circlepath")
        case .downloading, .waiting, .checking, .failed:
          DownloadStatusIcon(download: download, failure: downloader.failures[map.id], isStored: false,
                             isOutdated: false, cancels: true)
        case .stored:
          EmptyView()
        @unknown default:
          EmptyView()
        }
      }
    }
    .swipeActions { DeleteSwipeButton { isDeleting = true } }
    .confirmationDialog(name, isPresented: $isDeleting, titleVisibility: .visible) {
      Button(L("delete"), role: .destructive) { app.deleteMap(map) }
      Button(L("cancel"), role: .cancel) {}
    } message: {
      if isDamaged {
        Text(L("watch_map_damaged"))
      }
    }
  }

  private func subtitle(_ status: MapRow, tap: RowTap) -> String {
    let size = map.sizeBytes.formatted(.byteCount(style: .file))
    switch status {
    case .damaged: return tap == .download ? "\(L("watch_map_damaged")) • \(L("watch_download_again"))"
      : L("watch_map_damaged")
    case .damagedUnknown: return "\(L("watch_map_damaged")) • \(L("delete"))"
    case .outdated: return "\(size) • \(L("downloader_status_outdated"))"
    case .stored: return size
    case .downloading, .waiting, .checking, .failed: return downloader.statusText(of: map.id)
    @unknown default: return size
    }
  }
}

/// A map being downloaded: its progress, tap to be asked to cancel; a failed one with why, tap to retry, or to drop it
/// when the servers have no such file.
private struct DownloadingRow: View {
  @Environment(\.palette) private var palette
  let id: String
  let name: String
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var downloader: MapDownloader

  var body: some View {
    Button {
      downloader.perform(downloader.tap(on: id), on: .init(id: id, name: name), app: app)
    } label: {
      HStack {
        VStack(alignment: .leading) {
          MarqueeText(text: name)
          MarqueeText(text: downloader.statusText(of: id))
            .font(.footnote)
            .foregroundStyle(downloader.states[id] == .failed ? palette.danger : .secondary)
        }
        Spacer()
        DownloadStatusIcon(download: downloader.states[id], failure: downloader.failures[id], isStored: false,
                           isOutdated: false, cancels: true)
      }
    }
  }
}

/// The second line of a map a route needs: its size, then the words of the rows of Maps.
struct DownloadLine: View {
  @Environment(\.palette) private var palette
  let id: String
  let sizeBytes: Int64
  @EnvironmentObject private var downloader: MapDownloader

  var body: some View {
    let state = downloader.coreState(of: id)
    MarqueeText(text: state == .none ? sizeBytes.formatted(.byteCount(style: .file)) : downloader.statusText(of: id))
      // Another text is read from its start, not from where the last one had run to; another percent goes on.
      .id(state)
      .foregroundStyle(state == .failed ? palette.danger : .secondary)
  }
}

/// As the Wear OS rows' icons: the progress ring (with a cross where a tap cancels), the check of a stored map,
/// a failure, or the download arrow.
private struct DownloadStatusIcon: View {
  @Environment(\.palette) private var palette
  let download: MapDownloader.State?
  let failure: MapDownloader.Failure?
  let isStored: Bool
  let isOutdated: Bool
  let cancels: Bool

  var body: some View {
    switch download {
    case .downloading(let progress):
      ZStack {
        ProgressView(value: progress)
          .progressViewStyle(.circular)
          // The row's text tells it.
          .accessibilityHidden(true)
        if cancels {
          cancelMark
        }
      }
      .frame(width: 24, height: 24)
    case .checking:
      // Moments from being installed: not cancelled (the core's tap), so without the cross.
      ProgressView()
        .frame(width: 24, height: 24)
    case .failed:
      Image(systemName: failure?.canRetry == false ? "xmark.circle" : "exclamationmark.triangle")
        .foregroundStyle(palette.danger)
    case nil:
      if isStored {
        Image(systemName: "checkmark.circle.fill")
          .foregroundStyle(palette.good)
      } else if isOutdated {
        Image(systemName: "arrow.triangle.2.circlepath")
      } else {
        Image(systemName: "arrow.down.circle")
      }
    }
  }

  private var cancelMark: some View {
    // As large as the ring around it lets it be: the target is the whole row, which a tap cancels.
    Image(systemName: "xmark")
      .font(.system(size: 12, weight: .bold))
      .accessibilityLabel(L("cancel"))
  }
}

extension MapDownloader {
  /// The download's wearable::map_download::DownloadState: one going on waits without a network it may use.
  func coreState(of id: String) -> DownloadState {
    switch states[id] {
    case .downloading: WatchMapsCatalog.activeState(checking: false, hasNetwork: !silent.contains(id))
    case .checking: .checking
    case .failed: .failed
    case nil: .none
    }
  }

  /// The progress with the size or waiting for its network, or why it failed and, where a tap on the text does it, that
  /// it retries.
  func statusText(of id: String, tellsRetry: Bool = true) -> String {
    switch states[id] {
    case .downloading(let progress):
      let percent = "\(Int(progress * 100)) %"
      guard coreState(of: id) == .waiting else {
        // The size of its file, once known.
        guard let size = expectedBytes[id], size > 0 else { return percent }
        return "\(percent) • \(size.formatted(.byteCount(style: .file)))"
      }
      return "\(percent) • \(L(WatchMapsCatalog.waitingKey(allowsMobileData: Self.allowsMobileData)))"
    case .checking: return "100 %"
    case .failed:
      guard let failure = failures[id] else { return L("downloader_status_failed") }
      return failure.canRetry && tellsRetry ? "\(failure.text) • \(L("downloader_retry"))" : failure.text
    case nil: return ""
    }
  }

  /// The core's tap on a map that is not on the watch: download, also a retry, cancel, or drop what cannot be had.
  func tap(on id: String) -> RowTap {
    WatchMapsCatalog.downloadTap(coreState(of: id), failure: failures[id]?.reason ?? .none, stored: false)
  }

  /// What the core's tap on a row does: download (also a retry, when it fits now), ask to cancel, or drop; asking to
  /// delete is the row's.
  func perform(_ tap: RowTap, on row: Named, app: AppModel) {
    switch tap {
    case .download: Task { await app.downloadOrRefuse([row.id]) }
    case .cancel: cancelling = row
    case .dismiss: dismiss(row.id)
    case .none, .askDelete: break
    @unknown default: break
    }
  }

  /// Of the maps, those of the catalog: the others cannot be downloaded again.
  func knownMaps(_ ids: [String]) async -> Set<String> {
    var known = Set<String>()
    for id in ids where await map(id: id) != nil {
      known.insert(id)
    }
    return known
  }

  /// The localized names of the maps; for a file the catalog does not know, its words.
  func names(of ids: [String]) async -> [String: String] {
    var names: [String: String] = [:]
    for id in ids {
      names[id] = await name(of: id)
    }
    return names
  }
}

/// What is downloaded is dropped with the download, by a tap on any part of its row: asked once, over any screen.
/// Both answers in words: the system's cross alone would be read as the cancel itself.
struct CancelDownloadDialog: ViewModifier {
  @EnvironmentObject private var downloader: MapDownloader

  func body(content: Content) -> some View {
    let asked = downloader.cancelling
    let isAsking = asked.map { downloader.isDownloading($0.id) } ?? false
    content
      .confirmationDialog(asked?.name ?? "", isPresented: Binding(get: { isAsking }, set: {
        if !$0 {
          downloader.cancelling = nil
        }
      }), titleVisibility: .visible) {
        Button(L("continue_button")) {}
        Button(L("cancel_download"), role: .destructive) {
          if let asked {
            downloader.cancel(asked.id)
          }
        }
      }
      // Over by itself, there is nothing left to cancel; the next download of the same map is not asked about.
      .onChange(of: isAsking) {
        if !isAsking {
          downloader.cancelling = nil
        }
      }
  }
}

extension AppModel {
  /// Starts maps or terrain blocks with what comes with them (the core's download set: the world maps, the missing
  /// terrain, as on Wear OS) when all of it fits with the downloads going on; otherwise starts nothing and gives the
  /// bytes to free.
  func downloadIfFits(_ ids: [String]) async -> Int64? {
    let present = Set(library.maps.map(\.id).filter(hasMap))
    let (set, missing) = await downloader.downloadSet(ids, present: present)
    guard missing == 0 else { return missing }
    downloader.start(set)
    return nil
  }

  /// As downloadIfFits; when it does not fit, the rows of the files asked for tell the bytes to free.
  func downloadOrRefuse(_ ids: [String]) async {
    if let missing = await downloadIfFits(ids) {
      downloader.refuse(ids, missingBytes: missing)
    }
  }

  /// The size each row of the catalog or a map's card shows, by node id: what its download fetches and stores, the
  /// world maps and the terrain with it (the core's), as on Wear OS.
  func shownSizes(_ ids: [String]) async -> [String: Int64] {
    await downloader.shownSizes(of: ids, present: Set(library.maps.map(\.id).filter(hasMap)))
  }

  /// Maps of the catalog, their names kept for the list of maps on the watch.
  func downloadIfFits(_ nodes: [WatchCatalogNode]) async -> Int64? {
    nodes.forEach { library.rememberName($0.name, of: $0.nodeId) }
    return await downloadIfFits(nodes.map(\.nodeId))
  }
}

/// Maps on the servers: the one here, a search and the countries tree.
struct DownloadScreen: View {
  @Environment(\.palette) private var palette
  let parentId: String?
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var downloader: MapDownloader
  @State private var children: [WatchCatalogNode]?
  @State private var nearby: WatchCatalogNode?
  /// Whether the map first is the position's, or the place shown on the map's when the position is not known.
  @State private var isNearMe = true
  @State private var query = ""
  @State private var found: [WatchCatalogNode] = []
  /// Of a group: its name, and its maps not on the watch.
  @State private var group: WatchCatalogNode?
  @State private var notOnWatch: [WatchCatalogNode] = []
  /// The bytes to free when "Download All" did not fit.
  @State private var refused: Int64?
  /// The size each row shows, by node id: what a download of it brings (the core's).
  @State private var sizes: [String: Int64] = [:]
  @EnvironmentObject private var library: WatchLibrary

  /// The rows whose sizes are shown, and what changes them: a first country map brings the world maps, which the next
  /// ones then do not.
  private var shownIds: [String] {
    [parentId, nearby?.nodeId].compactMap { $0 } + (children ?? []).map(\.nodeId) + found.map(\.nodeId)
  }

  private var sizesKey: String {
    "\(shownIds.joined(separator: ","));\(library.maps.count);\(downloader.states.keys.filter(downloader.isActive).count)"
  }

  var body: some View {
    List {
      // As the phone's downloader of a country: all its maps at once. The row stays while they download, so
      // that the rows under the finger do not move.
      if parentId != nil, notOnWatch.count > 1 {
        let missing = notOnWatch.filter { !downloader.isActive($0.nodeId) }
        Section {
          Button {
            refused = nil
            Task { refused = await app.downloadIfFits(missing) }
          } label: {
            HStack {
              VStack(alignment: .leading) {
                MarqueeText(text: L("downloader_download_all_button"))
                MarqueeText(text: downloadAllStatus(missing))
                  .font(.footnote)
                  .foregroundStyle(refused == nil ? Color.secondary : palette.danger)
              }
              Spacer()
              Image(systemName: "arrow.down.circle")
            }
          }
          .tint(palette.good)
          .disabled(missing.isEmpty)
        }
      }
      if parentId == nil {
        if let nearby {
          Section(L(isNearMe ? "downloader_near_me_subtitle" : "watch_download_on_map")) {
            CatalogMapRow(node: nearby, size: sizes[nearby.nodeId])
          }
        }
        Section {
          TextField(L("downloader_search_field_hint"), text: $query)
          ForEach(found, id: \.nodeId) { node in
            CatalogMapRow(node: node, size: sizes[node.nodeId])
          }
        }
      }
      if query.isEmpty {
        Section {
          if let children {
            ForEach(children, id: \.nodeId) { node in
              if node.isMap {
                CatalogMapRow(node: node, size: sizes[node.nodeId])
              } else {
                NavigationLink(value: Screen.download(node.nodeId)) {
                  VStack(alignment: .leading) {
                    MarqueeText(text: node.name)
                    Text((sizes[node.nodeId] ?? node.sizeBytes).formatted(.byteCount(style: .file)))
                      .font(.footnote)
                      .foregroundStyle(.secondary)
                  }
                }
              }
            }
          } else {
            ProgressView()
              .frame(maxWidth: .infinity)
          }
        }
      }
    }
    .screenTitle(group?.name ?? L("download"))
    .task(id: library.maps.count) {
      if let parentId {
        group = await downloader.node(id: parentId)
        notOnWatch = await downloader.maps(in: parentId).filter { !app.hasMap($0.nodeId) }
      }
    }
    .task {
      var children = await downloader.children(of: parentId)
      // A whole country in one map: the map itself.
      if children.isEmpty, let parentId {
        children = await downloader.maps(in: parentId)
      }
      self.children = children
      // First the map here, as on Wear OS: the position's, else the place shown on the map's.
      if parentId == nil {
        isNearMe = model.myLocation != nil
        nearby = await downloader.map(at: model.myLocation?.coordinate ?? model.center)
      }
    }
    .task(id: sizesKey) {
      sizes = await app.shownSizes(shownIds)
    }
    .onChange(of: query) { _, query in
      Task { found = query.isEmpty ? [] : await downloader.search(query) }
    }
  }

  private func downloadAllStatus(_ missing: [WatchCatalogNode]) -> String {
    if let refused {
      return MapDownloader.Failure(reason: .noSpace, missingBytes: refused).text
    }
    return missing.isEmpty ? L("downloading")
      : (parentId.flatMap { sizes[$0] } ?? missing.reduce(0) { $0 + $1.sizeBytes }).formatted(.byteCount(style: .file))
  }
}

/// A map on the servers: its size, and whether it is on the watch or being downloaded. A tap downloads it,
/// asks to cancel its download or retries a failed one, where it was started.
private struct CatalogMapRow: View {
  @Environment(\.palette) private var palette
  let node: WatchCatalogNode
  /// What its download brings, the world maps and the terrain too (the core's); the catalog's until it is known.
  var size: Int64?
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var downloader: MapDownloader

  var body: some View {
    let download = downloader.states[node.nodeId]
    let tap = WatchMapsCatalog.downloadTap(downloader.coreState(of: node.nodeId), failure: downloader.failures[node.nodeId]?.reason ?? .none,
                                           stored: isStored)
    Button {
      if tap == .download {
        // With its name kept for the list of maps on the watch.
        Task {
          if let missing = await app.downloadIfFits([node]) {
            downloader.refuse([node.nodeId], missingBytes: missing)
          }
        }
      } else {
        downloader.perform(tap, on: .init(id: node.nodeId, name: node.name), app: app)
      }
    } label: {
      HStack {
        VStack(alignment: .leading) {
          MarqueeText(text: node.name)
          MarqueeText(text: download == nil ? (size ?? node.sizeBytes).formatted(.byteCount(style: .file))
            : downloader.statusText(of: node.nodeId))
            .font(.footnote)
            .foregroundStyle(download == .failed ? palette.danger : .secondary)
        }
        Spacer()
        DownloadStatusIcon(download: download, failure: downloader.failures[node.nodeId], isStored: isStored,
                           isOutdated: app.isOutdated(node.nodeId), cancels: true)
      }
    }
    .disabled(isStored && download == nil)
  }

  private var isStored: Bool {
    app.hasMap(node.nodeId) && !app.isOutdated(node.nodeId)
  }
}

/// Lists what the phone has and loads it; shows why it cannot when the phone does not answer.
private struct PhoneList<Item: Identifiable, Row: View>: View {
  /// Shown under the list, like how to get more into it.
  var hint: String?
  let load: () async throws -> [Item]
  @ViewBuilder let row: (Item) -> Row
  @State private var items: [Item]?
  @State private var failed = false

  var body: some View {
    List {
      if let items {
        ForEach(items, content: row)
      } else if failed {
        VStack(spacing: 8) {
          Image(systemName: "iphone.slash")
            .font(.title2)
          Text(L("watch_iphone_not_reachable"))
            .multilineTextAlignment(.center)
          Button(row: L("downloader_retry")) { Task { await reload() } }
        }
        .frame(maxWidth: .infinity)
      } else {
        ProgressView()
          .frame(maxWidth: .infinity)
      }
      if let hint {
        Text(hint)
          .font(.footnote)
          .foregroundStyle(.secondary)
          .listRowBackground(Color.clear)
      }
    }
    .task { await reload() }
  }

  private func reload() async {
    failed = false
    do {
      items = try await load()
    } catch {
      failed = true
    }
  }
}

private struct StatusIcon: View {
  @Environment(\.palette) private var palette
  enum Status {
    case available, pending, stored
  }

  let status: Status

  var body: some View {
    switch status {
    case .available: Image(systemName: "arrow.down.circle")
    case .pending: ProgressView().frame(width: 20, height: 20)
    case .stored: Image(systemName: "checkmark.circle.fill").foregroundStyle(palette.good)
    }
  }
}

struct PhoneMapsScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    PhoneList(load: { try await phone.listMaps() }) { map in
      Button {
        // One that does not fit is not asked for: its row says what to free.
        guard !phone.refusesForSpace([map]) else { return }
        Task { await app.perform { try await app.requestMaps([map]) } }
      } label: {
        HStack {
          VStack(alignment: .leading) {
            MarqueeText(text: map.name)
            // A map that did not come: why, as a download tells it; a tap asks again.
            if let failure = phone.mapFailures[map.id] {
              Text(failure.text)
                .font(.footnote)
                .foregroundStyle(palette.danger)
            } else {
              Text(map.sizeBytes.formatted(.byteCount(style: .file)))
                .font(.footnote)
                .foregroundStyle(.secondary)
            }
          }
          Spacer()
          StatusIcon(status: status(of: map))
        }
      }
      .disabled(status(of: map) == .pending)
    }
    .screenTitle(L("watch_from_iphone"))
  }

  private func status(of map: WatchPhoneMap) -> StatusIcon.Status {
    // Failed, it is asked for again from here.
    if phone.mapFailures[map.id] != nil {
      return .available
    }
    if app.pendingMaps.contains(map.id) {
      return .pending
    }
    let stored = library.maps.first { $0.id == map.id && !app.isDamaged($0.id) }
    return stored?.sizeBytes == map.sizeBytes ? .stored : .available
  }
}

/// As the phone's bookmarks and tracks: the lists, each shown or hidden on the map with its eye, then importing
/// more of them.
struct BookmarksScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    List {
      if !library.collections.isEmpty {
        Section(L("bookmark_lists")) {
          let allHidden = !library.collections.contains { $0.isVisible }
          Button(row: L(allHidden ? "bookmark_lists_show_all" : "bookmark_lists_hide_all")) {
            library.setAllVisible(allHidden)
          }
          ForEach(library.collections) { collection in
            row(collection)
              .deletedBySwipe(asking: collection.bookmarks.name, answer: L("delete_list")) {
                library.remove(collection: collection.id)
              }
          }
        }
      }
      Section {
        NavigationLink(value: Screen.importTracks) {
          MarqueeLabel(L("bookmarks_import"), systemImage: "square.and.arrow.down")
        }
      }
    }
    .screenTitle(L("bookmarks_and_tracks"))
  }

  /// The eye shows or hides the list on the map, the rest of the row opens it; as on the phone.
  private func row(_ collection: WatchLibrary.Collection) -> some View {
    HStack(spacing: 6) {
      Button {
        library.setVisible(!collection.isVisible, collection: collection.id)
      } label: {
        Image(systemName: collection.isVisible ? "eye" : "eye.slash")
          .foregroundStyle(collection.isVisible ? .primary : .secondary)
          .frame(width: 28, height: 36)
      }
      // A row with several buttons needs a style, or a tap triggers all of them.
      .buttonStyle(.touchTarget(top: 4, leading: 8, bottom: 4, trailing: 3))
      .accessibilityLabel(Spoken.named(collection.isVisible ? "hide" : "show", collection.bookmarks.name))
      Button {
        app.path.append(Screen.collection(collection.id))
      } label: {
        HStack {
          VStack(alignment: .leading, spacing: 1) {
            MarqueeText(text: collection.bookmarks.name)
            HStack {
              Label("\(collection.bookmarks.bookmarks.count)", systemImage: "bookmark")
              Label("\(collection.bookmarks.tracks.count)", systemImage: "scribble")
            }
            .font(.footnote)
            .foregroundStyle(.secondary)
            .told([Spoken.named("bookmarks", "\(collection.bookmarks.bookmarks.count)"),
                   Spoken.named("tracks_title", "\(collection.bookmarks.tracks.count)")].joined(separator: ", "))
          }
          Spacer(minLength: 0)
          Image(systemName: "chevron.right")
            .font(.footnote)
            .foregroundStyle(.secondary)
            .accessibilityHidden(true)
        }
        .contentShape(Rectangle())
      }
      .buttonStyle(.plain)
    }
  }
}

struct CollectionScreen: View {
  let id: UInt64
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary
  @State private var isAskingDelete = false

  var body: some View {
    if let collection = library.collections.first(where: { $0.id == id }) {
      let bookmarks = collection.bookmarks
      List {
        Toggle(row: L("show"), isOn: Binding(get: { collection.isVisible },
                                             set: { library.setVisible($0, collection: id) }))
        Button(row: L("search_show_on_map")) {
          library.setVisible(true, collection: id)
          app.showOnMap(bookmarks.bookmarks.map { ($0.latitude, $0.longitude) } +
            bookmarks.tracks.flatMap { $0.parts.flatMap(\.latLons) })
        }
        if !bookmarks.bookmarks.isEmpty {
          Section(L("bookmarks")) {
            ForEach(Array(bookmarks.bookmarks.enumerated()), id: \.offset) { index, bookmark in
              NavigationLink(value: Screen.bookmark(id, index)) {
                Label {
                  MarqueeText(text: bookmark.name)
                } icon: {
                  Circle().fill(Color(argb: bookmark.color)).frame(width: 12, height: 12)
                }
                .labelStyle(.row)
              }
              .deletedBySwipe(asking: bookmark.name) { library.removeBookmark(at: index, collection: id) }
            }
          }
        }
        if !bookmarks.tracks.isEmpty {
          Section(L("tracks_title")) {
            ForEach(Array(bookmarks.tracks.enumerated()), id: \.offset) { index, track in
              NavigationLink(value: Screen.track(id, index)) {
                HStack(spacing: 8) {
                  RouteThumbnail(lines: track.parts.map(\.latLons), color: Color(argb: track.color))
                  MarqueeText(text: track.name)
                }
              }
              .deletedBySwipe(asking: track.name) { library.removeTrack(at: index, collection: id) }
            }
          }
        }
        Button(row: L("delete_list"), role: .destructive) {
          isAskingDelete = true
        }
      }
      .screenTitle(bookmarks.name)
      // A whole list by a single tap: asked first, as a button so near the others is easy to hit.
      .confirmationDialog(bookmarks.name, isPresented: $isAskingDelete, titleVisibility: .visible) {
        Button(L("delete_list"), role: .destructive) {
          app.path.removeLast()
          library.remove(collection: id)
        }
        Button(L("cancel"), role: .cancel) {}
      }
    }
  }
}

/// Ways to travel, the order of buttons.
private let kRouteTypes: [(WatchRouteType, String)] = [(.pedestrian, "figure.walk"), (.bicycle, "bicycle")]

struct RouteTypeButtons: View {
  /// The usual way for this destination goes first.
  var first: WatchRouteType = .pedestrian
  let action: (WatchRouteType) -> Void

  var body: some View {
    HStack {
      ForEach(kRouteTypes.sorted { $0.0 == first && $1.0 != first }, id: \.1) { type, image in
        Button {
          action(type)
        } label: {
          Image(systemName: image)
            .font(.title3)
            .frame(maxWidth: .infinity, minHeight: 36)
        }
        // A row with several buttons needs a style, or a tap triggers all of them.
        .buttonStyle(.bordered)
        .accessibilityLabel(type.title)
      }
    }
  }
}

struct BookmarkScreen: View {
  @Environment(\.palette) private var palette
  let collectionId: UInt64
  let index: Int
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    if let collection = library.collections.first(where: { $0.id == collectionId }),
       collection.bookmarks.bookmarks.indices.contains(index) {
      let bookmark = collection.bookmarks.bookmarks[index]
      List {
        Button(row: L("search_show_on_map")) {
          library.setVisible(true, collection: collectionId)
          app.showOnMap([(bookmark.latitude, bookmark.longitude)])
        }
        if let action = app.wantedAction {
          Button {
            library.setVisible(true, collection: collectionId)
            app.takeWantedEnd(name: bookmark.name, latitude: bookmark.latitude, longitude: bookmark.longitude)
          } label: {
            Label {
              MarqueeText(text: action.title(ofRoutePoint: nil))
            } icon: {
              action.icon.image(size: 20)
            }
            .labelStyle(.row)
            .foregroundStyle(palette.action)
          }
        } else if navigator.canAddStop {
          Button {
            library.setVisible(true, collection: collectionId)
            app.addStop(name: bookmark.name, latitude: bookmark.latitude, longitude: bookmark.longitude)
          } label: {
            MarqueeLabel(L("placepage_add_stop"), systemImage: "plus.circle")
          }
        }
        if navigator.canChangeRoute, app.wantedAction == nil {
          Section(L("p2p_to_here")) {
            RouteTypeButtons { type in
              library.setVisible(true, collection: collectionId)
              app.route(to: bookmark.name, latitude: bookmark.latitude, longitude: bookmark.longitude, type: type)
            }
            .buttonsRow()
          }
        }
        DeleteRow(asking: bookmark.name) {
          app.path.removeLast()
          library.removeBookmark(at: index, collection: collectionId)
        }
      }
      .screenTitle(bookmark.name)
    }
  }
}

/// A track to follow, its main use on the watch: its shape, length and how far it is, then the way to follow
/// it, as the phone's place page of a track.
struct TrackScreen: View {
  let collectionId: UInt64
  let index: Int
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    if let collection = library.collections.first(where: { $0.id == collectionId }),
       collection.bookmarks.tracks.indices.contains(index) {
      let track = collection.bookmarks.tracks[index]
      List {
        Section {
          HStack(spacing: 10) {
            RouteThumbnail(lines: track.parts.map(\.latLons), color: Color(argb: track.color), size: 48)
            VStack(alignment: .leading, spacing: 2) {
              Text(WatchDistance(value: track.length, unit: .meters).formatted)
                .font(.headline)
              if let location = model.myLocation, let distance = track.distance(from: location) {
                let text = WatchDistance(value: distance, unit: .meters).formatted
                Label(text, systemImage: "location")
                  .font(.footnote)
                  .foregroundStyle(.secondary)
                  .accessibilityLabel(Spoken.named("placepage_distance", text))
              }
            }
            .lineLimit(1)
            .minimumScaleFactor(0.7)
          }
        }
        if navigator.canChangeRoute {
          Section(L("navigate_track")) {
            RouteTypeButtons { type in
              library.setVisible(true, collection: collectionId)
              app.follow(track, type: type)
            }
            .buttonsRow()
          }
        }
        Button(row: L("search_show_on_map")) {
          library.setVisible(true, collection: collectionId)
          app.showOnMap(track.parts.flatMap(\.latLons))
        }
        DeleteRow(asking: track.name) {
          app.path.removeLast()
          library.removeTrack(at: index, collection: collectionId)
        }
      }
      .screenTitle(track.name)
    }
  }
}

extension WatchBookmarks.Track {
  /// Meters along all its parts.
  var length: Double {
    parts.reduce(0) { total, part in
      let points = part.latLons.map { CLLocation(latitude: $0.0, longitude: $0.1) }
      return total + zip(points, points.dropFirst()).reduce(0) { $0 + $1.0.distance(from: $1.1) }
    }
  }

  /// To its nearest point, as the trails nearby tell it: a far start is not where it is entered (G3).
  func distance(from location: CLLocation) -> Double? {
    let latitude = location.coordinate.latitude, longitude = location.coordinate.longitude
    // Flat, by the latitude's scale: which point is the nearest; its distance on the earth.
    let scale = cos(latitude * .pi / 180)
    var nearest: (Double, Double)?
    var best = Double.infinity
    for part in parts {
      for point in part.latLons {
        let squared = pow(point.0 - latitude, 2) + pow((point.1 - longitude) * scale, 2)
        if squared < best {
          best = squared
          nearest = point
        }
      }
    }
    return nearest.map { location.distance(from: CLLocation(latitude: $0.0, longitude: $0.1)) }
  }

  /// The other way: the parts and their points in reverse.
  var reversedParts: [WatchPolyline] {
    parts.reversed().map { WatchPolyline(latLons: $0.latLons.reversed()) }
  }
}

/// The phone's lists to import, as GPX and KML files opened on the phone come to the watch.
struct PhoneBookmarksScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    PhoneList(hint: L("watch_import_hint"), load: { try await phone.listBookmarkCategories() }) {
      category in
      Button {
        Task { await app.perform { try await app.requestCollection(category.id) } }
      } label: {
        HStack {
          VStack(alignment: .leading) {
            MarqueeText(text: category.name)
            HStack {
              Label("\(category.bookmarksCount)", systemImage: "bookmark")
              Label("\(category.tracksCount)", systemImage: "scribble")
            }
            .font(.footnote)
            .foregroundStyle(.secondary)
          }
          Spacer()
          StatusIcon(status: status(of: category))
        }
      }
    }
    .screenTitle(L("bookmarks_import"))
  }

  private func status(of category: WatchBookmarkCategory) -> StatusIcon.Status {
    if app.pendingCollections.contains(category.id) {
      return .pending
    }
    return library.collection(named: category.name) != nil ? .stored : .available
  }
}

extension Color {
  init(argb: UInt32) {
    self.init(.sRGB, red: Double((argb >> 16) & 0xFF) / 255, green: Double((argb >> 8) & 0xFF) / 255,
              blue: Double(argb & 0xFF) / 255, opacity: Double(argb >> 24) / 255)
  }
}

extension WatchTrailKind {
  var systemImage: String {
    switch self {
    case .foot: "figure.walk"
    case .hiking: "figure.hiking"
    case .bicycle: "bicycle"
    case .mountainBike: "figure.outdoor.cycle"
    @unknown default: "figure.hiking"
    }
  }

  /// How to follow it.
  var routeType: WatchRouteType {
    switch self {
    case .bicycle, .mountainBike: .bicycle
    default: .pedestrian
    }
  }
}

struct TrailsScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel

  var body: some View {
    List {
      // The trails' layers are in Layers only (S3).
      if let trails = shownTrails {
        if trails.isEmpty {
          Text(L("search_not_found"))
            .foregroundStyle(.secondary)
        }
        ForEach(trails, id: \.self) { trail in
          Button { app.open(trail) } label: { TrailRow(trail: trail) }
        }
      } else {
        ProgressView()
          .frame(maxWidth: .infinity)
      }
    }
    .screenTitle(L("watch_trails_nearby"))
    .task { await app.findTrails() }
  }

  /// The trails of the layers turned on, all of them when none is.
  private var shownTrails: [WatchTrail]? {
    guard let trails = app.trails, model.showsHikingTrails || model.showsCyclingTrails else { return app.trails }
    return trails.filter { model.isTrailLayerOn(for: $0.kind) }
  }
}

private struct TrailRow: View {
  let trail: WatchTrail
  @EnvironmentObject private var navigator: Navigator
  /// Read when the row shows.
  @State private var lines: [[(Double, Double)]] = []
  /// Nil while it is read, or when the maps have no heights.
  @State private var elevation: WatchElevation?

  /// How hard it is to walk or ride, from green, the easiest, through yellow to red.
  private var difficulty: Color? {
    elevation.flatMap { ElevationView.difficultyColor($0, type: trail.kind.routeType) }
  }

  /// Of the trail itself, along its lines; of its chart when there are heights.
  private var length: Double? {
    if let length = elevation?.distances.last?.doubleValue {
      return length
    }
    let meters = lines.reduce(0.0) { total, line in
      zip(line, line.dropFirst()).reduce(total) { sum, pair in
        sum + CLLocation(latitude: pair.0.0, longitude: pair.0.1)
          .distance(from: CLLocation(latitude: pair.1.0, longitude: pair.1.1))
      }
    }
    return meters > 0 ? meters : nil
  }

  private var facts: some View {
    HStack(spacing: 4) {
      size
      if length != nil {
        Text("•")
          .foregroundStyle(.secondary)
      }
      distance
    }
  }

  /// The trail's length after a dot of how hard it is to walk or ride (by its heights).
  @ViewBuilder private var size: some View {
    if let length {
      HStack(spacing: 4) {
        if let difficulty {
          Circle()
            .fill(difficulty)
            .frame(width: 7, height: 7)
        }
        Text(WatchDistance(value: length, unit: .meters).formatted)
      }
    }
  }

  /// How far it is from the user.
  private var distance: some View {
    HStack(spacing: 4) {
      Image(systemName: "location")
      Text(WatchDistance(value: trail.distanceMeters, unit: .meters).formatted)
    }
    .foregroundStyle(.secondary)
  }

  var body: some View {
    HStack(spacing: 8) {
      RouteThumbnail(lines: lines, color: Color(argb: trail.argb))
        .overlay {
          if lines.isEmpty {
            Image(systemName: trail.kind.systemImage)
              .foregroundStyle(Color(argb: trail.argb))
          }
        }
      VStack(alignment: .leading, spacing: 1) {
        HStack(spacing: 3) {
          Image(systemName: trail.kind.systemImage)
            .foregroundStyle(Color(argb: trail.argb))
            .accessibilityHidden(true)
          MarqueeText(text: trail.name)
        }
        .font(.footnote.weight(.semibold))
        Marquee { facts }
          .font(.caption2)
          .told([length.map { Spoken.named("length", WatchDistance(value: $0, unit: .meters).formatted) },
                 Spoken.named("placepage_distance", WatchDistance(value: trail.distanceMeters, unit: .meters).formatted)]
              .compactMap(\.self).joined(separator: ", "))
      }
    }
    .task(id: ObjectIdentifier(trail)) {
      lines = await navigator.lines(of: trail).map(\.latLons)
      elevation = await navigator.elevation(of: trail)
    }
  }
}

/// A trail opened from its card on the map: a place to go to, or a way to follow.
struct TrailScreen: View {
  let trail: WatchTrail
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @State private var isReversed = false

  var body: some View {
    List {
      if let action = app.trailAction {
        Button { app.route(to: trail) } label: {
          Label {
            MarqueeText(text: action.title(ofRoutePoint: nil))
          } icon: {
            action.icon.image(size: 20)
          }
          .labelStyle(.row)
          .foregroundStyle(palette.action)
        }
      }
      Button(row: L("search_show_on_map")) { app.showWhole(trail) }
      if navigator.canChangeRoute {
        Section(L("watch_follow_trail")) {
          Toggle(row: L("reverse_route"), isOn: $isReversed)
          RouteTypeButtons(first: trail.kind.routeType) { type in
            app.follow(trail, type: type, reverse: isReversed)
          }
          .buttonsRow()
        }
      }
      // Of the card it was opened from.
      if let elevation = app.previewElevation {
        Section {
          ElevationView(elevation: elevation, type: trail.kind.routeType)
        }
      }
    }
    .screenTitle(trail.name)
  }
}
