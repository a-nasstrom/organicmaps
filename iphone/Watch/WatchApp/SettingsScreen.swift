import SwiftUI

/// The phone's settings that apply on the watch.
struct SettingsScreen: View {
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var workout: WorkoutSession
  @EnvironmentObject private var voice: VoiceGuide
  @AppStorage(Navigator.turnHapticsKey) private var turnHaptics = true
  @AppStorage(Navigator.stopConfirmationKey) private var stopConfirmation = true
  @AppStorage(Navigator.autoPauseKey) private var autoPause = true
  @AppStorage(Navigator.lapsKey) private var laps = false
  @AppStorage(Navigator.backSettingKey) private var backSetting = WatchBackSetting.track
  @AppStorage(WatchPanelForm.key) private var panelForm = WatchPanelForm.usual
  @AppStorage(MapDownloader.allowsCellularKey) private var allowsCellular = true
#if DEBUG
  @AppStorage(PointPick.lookKey) private var pickMark = WatchPickMarkLook.ring.rawValue
#endif

  var body: some View {
    List {
      // The core's groups, the same as on Wear OS (wearable::screen::GetSettings).
      ForEach(Self.groups, id: \.header) { group in
        Section(title(of: group.header)) {
          ForEach(group.rows, id: \.self) { row($0) }
        }
      }
#if DEBUG
      // For trials of the tilted map; not for the users, so not translated.
      Picker("Tilt (debug)", selection: $model.tiltSetting) {
        ForEach([-1.0, 0, 20, 25, 30, 35], id: \.self) { degrees in
          Text(verbatim: degrees < 0 ? "Auto" : "\(Int(degrees))°")
        }
      }
      Picker("Pick mark (debug)", selection: $pickMark) {
        ForEach(Array(["Ring", "Pin", "Brackets", "Crosshair"].enumerated()), id: \.offset) { Text(verbatim: $1) }
      }
#endif
    }
    .navigationTitle(L("settings"))
  }

  private struct Group {
    let header: WatchSettingsRow
    var rows: [WatchSettingsRow] = []
  }

  /// The core's settings as sections: each header with its rows.
  private static let groups: [Group] = {
    var groups: [Group] = []
    for row in WatchLists.settings().compactMap({ WatchSettingsRow(rawValue: $0.intValue) }) {
      switch row {
      case .outingScreenGroup, .mapGroup, .outingGroup, .systemGroup: groups.append(Group(header: row))
      default: groups[groups.count - 1].rows.append(row)
      }
    }
    return groups
  }()

  private func title(of header: WatchSettingsRow) -> String {
    switch header {
    case .outingScreenGroup: L("watch_outing_screen")
    case .outingGroup: L("watch_outing")
    case .systemGroup: L("watch_system")
    default: L("map")
    }
  }

  @ViewBuilder private func row(_ row: WatchSettingsRow) -> some View {
    switch row {
    case .panel:
      Picker(marquee: L("watch_panel"), selection: $panelForm) {
        Text(L("watch_panel_usual")).tag(WatchPanelForm.usual)
        Text(L("watch_panel_minimal")).tag(WatchPanelForm.minimal)
      }
    case .appearance:
      Picker(marquee: L("pref_appearance_title"), selection: $model.appearance) {
        ForEach(MapModel.Appearance.allCases, id: \.self) { appearance in
          Text(appearance.title).tag(appearance)
        }
      }
    case .compass:
      Toggle(isOn: $model.usesCompass) {
        VStack(alignment: .leading, spacing: 1) {
          MarqueeText(text: L("watch_compass"))
          MarqueeText(text: L("watch_compass_hint"))
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
    case .autoZoom: Toggle(L("pref_map_auto_zoom"), isOn: $model.autoZoom)
    case .zoomButtons: Toggle(L("pref_zoom_title"), isOn: $model.showsZoomButtons)
    case .largeLabels: Toggle(L("big_font"), isOn: $model.largeFont)
    case .bookmarkNames:
      Picker(marquee: L("bookmarks_text_placement_title"), selection: $model.namePlacement) {
        Text(L("show_to_the_right")).tag(WatchNamePlacement.right)
        Text(L("show_at_the_bottom")).tag(WatchNamePlacement.bottom)
        Text(L("hide")).tag(WatchNamePlacement.hidden)
      }
    case .autoPause: Toggle(L("watch_auto_pause"), isOn: $autoPause)
    // Each kilometer or mile and by hand; off by default.
    case .laps: Toggle(L("watch_laps"), isOn: $laps)
    case .stopConfirmation: Toggle(L("watch_stop_confirmation"), isOn: $stopConfirmation)
    case .turnTaps: Toggle(L("watch_turn_haptics"), isOn: $turnHaptics)
    case .voice: Toggle(L("pref_tts_enable_title"), isOn: $voice.isEnabled)
    case .gpsAccuracy:
      // Each choice tells what it costs in one line, rather than a long note under the list.
      Picker(selection: $model.gpsMode) {
        gpsMode(.auto, title: L("auto"), hint: L("watch_gps_auto_hint"))
        gpsMode(.maximum, title: L("watch_gps_maximum"), hint: L("watch_gps_maximum_hint"))
        gpsMode(.saving, title: L("watch_gps_saving"), hint: L("watch_gps_saving_hint"))
      } label: {
        MarqueeText(text: L("watch_gps_accuracy"))
      }
    case .maxHeartRate:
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
        ForEach(WatchLists.maxHeartRates().map(\.intValue).filter { $0 > 0 }, id: \.self) { beats in
          Text("\(beats)").tag(beats)
        }
      } label: {
        MarqueeText(text: L("watch_max_heart_rate"))
      }
    case .routingOptions:
      NavigationLink(value: Screen.routeOptions) {
        MarqueeText(text: L("driving_options_title"))
      }
    case .backLeads:
      Picker(marquee: L("watch_back_leads"), selection: $backSetting) {
        MarqueeText(text: WatchBackMode.track.title).tag(WatchBackSetting.track)
        MarqueeText(text: WatchBackMode.shortest.title).tag(WatchBackSetting.shortest)
        MarqueeText(text: L("watch_back_ask")).tag(WatchBackSetting.ask)
      }
    case .units:
      Picker(marquee: L("measurement_units"), selection: $model.imperialUnits) {
        Text(L("kilometres")).tag(false)
        Text(L("miles")).tag(true)
      }
    case .mobileData: Toggle(L("mobile_data"), isOn: $allowsCellular)
    case .version:
      if let version = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String {
        Text(String(format: L("version"), version))
          .font(.footnote)
          .foregroundStyle(.secondary)
          .listRowBackground(Color.clear)
      }
    // The minimal panel is not drawn yet.
    case .panel: EmptyView()
    // The group headers are the sections; Health Connect is Wear OS's.
    case .outingScreenGroup, .mapGroup, .outingGroup, .systemGroup, .healthConnect: EmptyView()
    @unknown default: EmptyView()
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
    (.unpaved, "avoid_unpaved"), (.ferry, "avoid_ferry"), (.steps, "avoid_steps"),
    (.difficultTrails, "avoid_difficult_trails"),
  ]
  private static let types: [(WatchRouteType, String)] = [(.pedestrian, "figure.walk"), (.bicycle, "bicycle")]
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
          // Their routes weigh the climbs and the surfaces.
          Toggle(L("watch_prefer_flat"), isOn: preference(WatchRouter.prefersFlat, WatchRouter.setPrefersFlat, type))
          Toggle(L("watch_prefer_paved"), isOn: preference(WatchRouter.prefersPaved, WatchRouter.setPrefersPaved, type))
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
