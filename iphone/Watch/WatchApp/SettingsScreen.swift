import SwiftUI

/// The phone's settings that apply on the watch.
struct SettingsScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var library: WatchLibrary
  @EnvironmentObject private var downloader: MapDownloader
  @EnvironmentObject private var workout: WorkoutSession
  /// As the phone's badge of the downloader: maps or terrain to update.
  @State private var hasUpdates = false
  @AppStorage(Navigator.turnHapticsKey) private var turnHaptics = true
  @AppStorage(Navigator.stopConfirmationKey) private var stopConfirmation = true
  @AppStorage(MapDownloader.allowsCellularKey) private var allowsCellular = true

  var body: some View {
    List {
      // What is set up once, kept out of the menu used on the way.
      Section {
        NavigationLink(value: Screen.maps) {
          HStack {
            MarqueeLabel(L("download_maps"), systemImage: "arrow.down.circle")
            if hasUpdates {
              Spacer()
              Circle()
                .fill(.red)
                .frame(width: 8, height: 8)
            }
          }
        }
      }
      Section(L("general_settings")) {
        Picker(marquee: L("pref_appearance_title"), selection: $model.appearance) {
          ForEach(MapModel.Appearance.allCases, id: \.self) { appearance in
            Text(appearance.title).tag(appearance)
          }
        }
        Picker(marquee: L("measurement_units"), selection: $model.imperialUnits) {
          Text(L("kilometres")).tag(false)
          Text(L("miles")).tag(true)
        }
      }
      Section(L("map")) {
        Toggle(L("pref_zoom_title"), isOn: $model.showsZoomButtons)
        Toggle(L("pref_map_3d_buildings_title"), isOn: $model.buildings3d)
        Picker(marquee: L("bookmarks_text_placement_title"), selection: $model.namePlacement) {
          Text(L("show_to_the_right")).tag(WatchNamePlacement.right)
          Text(L("show_at_the_bottom")).tag(WatchNamePlacement.bottom)
          Text(L("hide")).tag(WatchNamePlacement.hidden)
        }
        Toggle(isOn: $model.usesCompass) {
          VStack(alignment: .leading, spacing: 1) {
            MarqueeText(text: L("watch_compass"))
            MarqueeText(text: L("watch_compass_hint"))
              .font(.caption2)
              .foregroundStyle(.secondary)
          }
        }
        Toggle(L("big_font"), isOn: $model.largeFont)
        Toggle(L("transliteration_title"), isOn: $model.transliteration)
      }
      Section(L("prefs_group_route")) {
        Toggle(L("pref_map_auto_zoom"), isOn: $model.autoZoom)
        Toggle(L("watch_turn_haptics"), isOn: $turnHaptics)
        NavigationLink {
          TapsLegendScreen()
        } label: {
          MarqueeText(text: L("watch_taps_legend"))
        }
        Toggle(L("watch_stop_confirmation"), isOn: $stopConfirmation)
        NavigationLink(value: Screen.routeOptions) {
          MarqueeText(text: L("driving_options_title"))
        }
      }
      Section {
        // Each choice tells what it costs in one line, rather than a long note under the list.
        Picker(selection: $model.gpsMode) {
          gpsMode(.auto, title: L("auto"), hint: L("watch_gps_auto_hint"))
          gpsMode(.maximum, title: L("watch_gps_maximum"), hint: L("watch_gps_maximum_hint"))
          gpsMode(.saving, title: L("watch_gps_saving"), hint: L("watch_gps_saving_hint"))
        } label: {
          MarqueeText(text: L("watch_gps_accuracy"))
        }
        // The zones of the heart rate count from it: by the age in Health, or as the user knows it.
        Picker(selection: $workout.maxHeartRateSetting) {
          VStack(alignment: .leading, spacing: 1) {
            MarqueeText(text: L("auto"))
            MarqueeText(text: workout.ageMaxHeartRate.map { String(format: L("watch_by_age"), Int($0.rounded())) }
              ?? L("watch_age_unknown"))
              .font(.caption2)
              .foregroundStyle(.secondary)
          }
          .tag(0)
          ForEach(Array(stride(from: 120, through: 220, by: 5)), id: \.self) { beats in
            Text("\(beats)").tag(beats)
          }
        } label: {
          MarqueeText(text: L("watch_max_heart_rate"))
        }
      }
      Section(L("prefs_group_network")) {
        Toggle(L("mobile_data"), isOn: $allowsCellular)
      }
      if let version = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String {
        Text(String(format: L("version"), version))
          .font(.footnote)
          .foregroundStyle(.secondary)
          .listRowBackground(Color.clear)
      }
    }
    .navigationTitle(L("settings"))
    .task(id: [downloader.states.count, library.maps.count, model.terrainChanges]) {
      hasUpdates = await !app.mapUpdates().isEmpty
    }
  }

  private func gpsMode(_ mode: WatchGpsMode, title: String, hint: String) -> some View {
    VStack(alignment: .leading, spacing: 1) {
      MarqueeText(text: title)
      MarqueeText(text: hint)
        .font(.caption2)
        .foregroundStyle(.secondary)
    }
    .tag(mode)
  }
}

/// The roads to avoid for each type of route, as the phone's routing options.
struct RouteOptionsScreen: View {
  private static let roads: [(WatchRoads, String)] = [
    (.toll, "avoid_tolls"), (.motorway, "avoid_motorways"), (.unpaved, "avoid_unpaved"), (.ferry, "avoid_ferry"),
    (.steps, "avoid_steps"), (.difficultTrails, "avoid_difficult_trails"),
  ]
  private static let types: [(WatchRouteType, String)] = [(.pedestrian, "figure.walk"), (.bicycle, "bicycle"),
                                                          (.car, "car.fill")]
  /// Redraws after a change; the options live in the core's settings.
  @State private var changes = 0

  var body: some View {
    List {
      ForEach(Self.types, id: \.1) { type, image in
        let supported = WatchRouter.supportedRoads(for: type)
        Section {
          ForEach(Self.roads.filter { supported.contains($0.0) }, id: \.1) { road, key in
            Toggle(L(key), isOn: Binding(get: { _ = changes; return WatchRouter.avoidedRoads(for: type).contains(road) },
                                         set: { avoid in
                                           var roads = WatchRouter.avoidedRoads(for: type)
                                           if avoid {
                                             roads.insert(road)
                                           } else {
                                             roads.remove(road)
                                           }
                                           WatchRouter.setAvoidedRoads(roads, for: type)
                                           changes += 1
                                         }))
          }
          // Walking and cycling only: their routes weigh the climbs and the surfaces.
          if type != .car {
            Toggle(L("watch_prefer_flat"), isOn: preference(WatchRouter.prefersFlat, WatchRouter.setPrefersFlat, type))
            Toggle(L("watch_prefer_paved"),
                   isOn: preference(WatchRouter.prefersPaved, WatchRouter.setPrefersPaved, type))
          }
        } header: {
          Image(systemName: image)
        }
      }
    }
    .navigationTitle(L("driving_options_title"))
  }

  /// A soft preference kept in the core's settings, redrawn after a change.
  private func preference(_ get: @escaping (WatchRouteType) -> Bool, _ set: @escaping (Bool, WatchRouteType) -> Void,
                          _ type: WatchRouteType) -> Binding<Bool> {
    Binding(get: { _ = changes; return get(type) }, set: { set($0, type); changes += 1 })
  }
}

/// What each tap on the wrist during navigation means, as a legend: a tap on a row plays it, to learn them
/// before the way.
private struct TapsLegendScreen: View {
  private typealias Tap = Navigator.Tap

  private static let taps: [(key: String, image: String, color: Color, haptic: WKHapticType)] = [
    ("watch_tap_approaching", "bell.fill", .white, Tap.approaching),
    ("watch_tap_left", "arrow.turn.up.left", .white, Tap.left),
    ("watch_tap_right", "arrow.turn.up.right", .white, Tap.right),
    ("watch_tap_other_turn", "arrow.up", .white, Tap.otherTurn),
    ("watch_turn_around", "arrow.uturn.backward", .orange, Tap.turnAround),
    ("watch_off_route", "exclamationmark.triangle.fill", .red, Tap.offRoute),
    ("watch_tap_back_on_route", "checkmark.circle.fill", .green, Tap.backOnRoute),
    ("watch_route_start", "flag.fill", .green, Tap.routeStart),
    ("watch_tap_arrival", "flag.checkered", .green, Tap.arrival),
  ]

  var body: some View {
    List {
      Section {
        ForEach(Self.taps, id: \.key) { tap in
          Button {
            WKInterfaceDevice.current().play(tap.haptic)
          } label: {
            Label {
              MarqueeText(text: L(tap.key))
            } icon: {
              Image(systemName: tap.image)
                .foregroundStyle(tap.color)
            }
          }
        }
      } footer: {
        Text(L("watch_taps_legend_hint"))
      }
    }
    .navigationTitle(L("watch_taps_legend"))
  }
}
