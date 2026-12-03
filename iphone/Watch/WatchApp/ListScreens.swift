import SwiftUI

struct MenuScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      if navigator.phase != .idle {
        Button(role: .destructive) {
          navigator.cancel()
          app.path.removeAll()
        } label: {
          VStack(alignment: .leading) {
            Label(L("navigation_stop_button"), systemImage: "xmark.circle")
            if let name = navigator.destination?.name, !name.isEmpty {
              Text(name)
                .font(.footnote)
                .foregroundStyle(.secondary)
            }
          }
        }
      } else if let polyline = phone.routeState.polyline {
        Button {
          app.showOnMap(polyline.latLons)
        } label: {
          VStack(alignment: .leading) {
            Label(L("watch_route_from_iphone"), systemImage: "point.topleft.down.to.point.bottomright.curvepath")
            if let remaining = phone.details?.remainingDistance {
              Text(remaining.formatted)
                .font(.footnote)
                .foregroundStyle(.secondary)
            }
          }
        }
      }
      NavigationLink(value: Screen.maps) {
        Label(L("watch_maps"), systemImage: "map")
      }
      NavigationLink(value: Screen.bookmarks) {
        Label(L("bookmarks_and_tracks"), systemImage: "bookmark")
      }
    }
    .navigationTitle("Organic Maps")
  }
}

struct MapsScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    List {
      Section(L("watch_on_watch")) {
        if library.maps.isEmpty {
          Text(L("downloader_no_downloaded_maps_title"))
            .foregroundStyle(.secondary)
        }
        ForEach(library.maps) { map in
          VStack(alignment: .leading) {
            Text(map.name)
            Text(map.sizeBytes.formatted(.byteCount(style: .file)))
              .font(.footnote)
              .foregroundStyle(.secondary)
          }
          .swipeActions {
            Button(role: .destructive) {
              app.deleteMap(map)
            } label: {
              Label(L("delete"), systemImage: "trash")
            }
          }
        }
      }
      Section {
        NavigationLink(value: Screen.phoneMaps) {
          Label(L("watch_from_iphone"), systemImage: "iphone")
        }
      }
    }
    .navigationTitle(L("watch_maps"))
  }
}

/// Lists what the phone has and loads it; shows why it cannot when the phone does not answer.
private struct PhoneList<Item: Identifiable, Row: View>: View {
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
          Button(L("downloader_retry")) { Task { await reload() } }
        }
        .frame(maxWidth: .infinity)
      } else {
        ProgressView()
          .frame(maxWidth: .infinity)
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
  enum Status {
    case available, pending, stored
  }

  let status: Status

  var body: some View {
    switch status {
    case .available: Image(systemName: "arrow.down.circle")
    case .pending: ProgressView().frame(width: 20, height: 20)
    case .stored: Image(systemName: "checkmark.circle.fill").foregroundStyle(.green)
    }
  }
}

struct PhoneMapsScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    PhoneList(load: { try await phone.listMaps() }) { map in
      Button {
        Task { await app.perform { try await app.requestMaps([map]) } }
      } label: {
        HStack {
          VStack(alignment: .leading) {
            Text(map.name)
            Text(map.sizeBytes.formatted(.byteCount(style: .file)))
              .font(.footnote)
              .foregroundStyle(.secondary)
          }
          Spacer()
          StatusIcon(status: status(of: map))
        }
      }
      .disabled(status(of: map) == .pending)
    }
    .navigationTitle(L("watch_from_iphone"))
  }

  private func status(of map: WatchPhoneMap) -> StatusIcon.Status {
    if app.pendingMaps.contains(map.id) {
      return .pending
    }
    let stored = library.maps.first { $0.id == map.id }
    return stored?.sizeBytes == map.sizeBytes ? .stored : .available
  }
}

struct BookmarksScreen: View {
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    List {
      if !library.collections.isEmpty {
        Section(L("watch_on_watch")) {
          ForEach(library.collections) { collection in
            NavigationLink(value: Screen.collection(collection.id)) {
              HStack {
                Image(systemName: collection.isVisible ? "eye" : "eye.slash")
                  .foregroundStyle(.secondary)
                Text(collection.bookmarks.name)
              }
            }
          }
        }
      }
      Section {
        NavigationLink(value: Screen.phoneBookmarks) {
          Label(L("watch_from_iphone"), systemImage: "iphone")
        }
      }
    }
    .navigationTitle(L("bookmarks_and_tracks"))
  }
}

struct CollectionScreen: View {
  let id: UInt64
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    if let collection = library.collections.first(where: { $0.id == id }) {
      let bookmarks = collection.bookmarks
      List {
        Toggle(L("show"), isOn: Binding(get: { collection.isVisible },
                                        set: { library.setVisible($0, collection: id) }))
        Button(L("search_show_on_map")) {
          library.setVisible(true, collection: id)
          app.showOnMap(bookmarks.bookmarks.map { ($0.latitude, $0.longitude) } +
            bookmarks.tracks.flatMap { $0.parts.flatMap(\.latLons) })
        }
        if !bookmarks.bookmarks.isEmpty {
          Section(L("bookmarks")) {
            ForEach(Array(bookmarks.bookmarks.enumerated()), id: \.offset) { index, bookmark in
              NavigationLink(value: Screen.bookmark(id, index)) {
                Label {
                  Text(bookmark.name)
                } icon: {
                  Circle().fill(Color(argb: bookmark.color)).frame(width: 12, height: 12)
                }
              }
            }
          }
        }
        if !bookmarks.tracks.isEmpty {
          Section(L("tracks_title")) {
            ForEach(Array(bookmarks.tracks.enumerated()), id: \.offset) { index, track in
              NavigationLink(value: Screen.track(id, index)) {
                Label {
                  Text(track.name)
                } icon: {
                  Capsule().fill(Color(argb: track.color)).frame(width: 14, height: 5)
                }
              }
            }
          }
        }
        Button(L("delete"), role: .destructive) {
          app.path.removeLast()
          library.remove(collection: id)
        }
      }
      .navigationTitle(bookmarks.name)
    }
  }
}

/// Ways to travel, the order of buttons.
private let kRouteTypes: [(WatchRouteType, String)] = [(.pedestrian, "figure.walk"), (.bicycle, "bicycle"),
                                                        (.car, "car.fill")]

private struct RouteTypeButtons: View {
  let action: (WatchRouteType) -> Void

  var body: some View {
    HStack {
      ForEach(kRouteTypes, id: \.1) { type, image in
        Button {
          action(type)
        } label: {
          Image(systemName: image)
            .font(.title3)
            .frame(maxWidth: .infinity, minHeight: 36)
        }
        // A row with several buttons needs a style, or a tap triggers all of them.
        .buttonStyle(.bordered)
      }
    }
  }
}

struct BookmarkScreen: View {
  let collectionId: UInt64
  let index: Int
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    if let collection = library.collections.first(where: { $0.id == collectionId }),
       collection.bookmarks.bookmarks.indices.contains(index) {
      let bookmark = collection.bookmarks.bookmarks[index]
      List {
        Button(L("search_show_on_map")) {
          library.setVisible(true, collection: collectionId)
          app.showOnMap([(bookmark.latitude, bookmark.longitude)])
        }
        Section(L("p2p_to_here")) {
          RouteTypeButtons { type in
            library.setVisible(true, collection: collectionId)
            app.route(to: bookmark.name, latitude: bookmark.latitude, longitude: bookmark.longitude, type: type)
          }
          .listRowBackground(Color.clear)
        }
      }
      .navigationTitle(bookmark.name)
    }
  }
}

struct TrackScreen: View {
  let collectionId: UInt64
  let index: Int
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    if let collection = library.collections.first(where: { $0.id == collectionId }),
       collection.bookmarks.tracks.indices.contains(index) {
      let track = collection.bookmarks.tracks[index]
      List {
        Button(L("search_show_on_map")) {
          library.setVisible(true, collection: collectionId)
          app.showOnMap(track.parts.flatMap(\.latLons))
        }
        Section(L("navigate_track")) {
          RouteTypeButtons { type in
            library.setVisible(true, collection: collectionId)
            app.follow(track, type: type)
          }
          .listRowBackground(Color.clear)
        }
      }
      .navigationTitle(track.name)
    }
  }
}

struct PhoneBookmarksScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var library: WatchLibrary

  var body: some View {
    PhoneList(load: { try await phone.listBookmarkCategories() }) { category in
      Button {
        Task { await app.perform { try await app.requestCollection(category.id) } }
      } label: {
        HStack {
          VStack(alignment: .leading) {
            Text(category.name)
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
    .navigationTitle(L("watch_from_iphone"))
  }

  private func status(of category: WatchBookmarkCategory) -> StatusIcon.Status {
    if app.pendingCollections.contains(category.id) {
      return .pending
    }
    return library.collections.contains { $0.id == category.id } ? .stored : .available
  }
}

extension Color {
  init(argb: UInt32) {
    self.init(.sRGB, red: Double((argb >> 16) & 0xFF) / 255, green: Double((argb >> 8) & 0xFF) / 255,
              blue: Double(argb & 0xFF) / 255, opacity: Double(argb >> 24) / 255)
  }
}
