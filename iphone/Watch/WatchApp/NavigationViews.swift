import Charts
import CoreLocation
import SwiftUI
import WatchKit

/// The next turn, as at the top of the phone's navigation screen: its direction, the distance to it, the
/// street after it and the turn after it when that one follows soon.
struct TurnPanel: View {
  let details: WatchNavigationDetails

  /// One thin row, so that the map stays seen on the smallest watch: the turn, its distance, the street running
  /// in the rest of the line, the turn after it small at the end.
  var body: some View {
    HStack(spacing: 6) {
      Image(systemName: details.turn.systemImage)
        .font(.system(size: 17, weight: .semibold))
        .overlay(alignment: .bottomTrailing) {
          if let exit = details.roundaboutExit {
            Text("\(exit)")
              .font(.system(size: 9, weight: .bold))
              .offset(x: 4, y: 4)
          }
        }
        .frame(minWidth: 20)
      if let distance = details.distanceToTurn {
        Text(distance.formatted)
          .font(.system(size: 16, weight: .semibold, design: .rounded).monospacedDigit())
          .lineLimit(1)
          .fixedSize()
      }
      if let street = details.nextStreet {
        MarqueeText(text: street)
          .font(.system(size: 12))
          .opacity(0.9)
      } else {
        Spacer(minLength: 0)
      }
      if let then = details.thenTurn {
        Image(systemName: then.systemImage)
          .font(.system(size: 11, weight: .semibold))
          .opacity(0.75)
      }
    }
    .foregroundStyle(.white)
    .padding(.horizontal, 10)
    .frame(height: 28)
    .background(Color.navigationPanel, in: RoundedRectangle(cornerRadius: 12))
    // A banner, not a control: touches go to the map under it.
    .allowsHitTesting(false)
  }
}

/// The next turn while it is far: its sign and distance in a small pill under the clock, so that the map is seen; the
/// panel tells it in full shortly before it (wearable::screen::IsTurnPanelDue), as on Wear OS.
struct TurnSign: View {
  let details: WatchNavigationDetails

  var body: some View {
    HStack(spacing: 4) {
      Image(systemName: details.turn.systemImage)
        .font(.system(size: 13, weight: .semibold))
      if let distance = details.distanceToTurn {
        Text(distance.formatted)
          .font(.system(size: 14, weight: .semibold, design: .rounded).monospacedDigit())
          .lineLimit(1)
          .fixedSize()
      }
    }
    .foregroundStyle(.white)
    .padding(.horizontal, 9)
    .frame(height: 24)
    .background(Color.navigationPanel, in: Capsule())
    .allowsHitTesting(false)
    .accessibilityElement(children: .combine)
  }
}

/// A state of the navigation instead of the next turn: off the route, recalculating.
struct StatusPanel: View {
  let text: String
  let systemImage: String?
  let color: Color
  var imageColor: Color = .white
  /// Turns the image, degrees clockwise: an arrow pointing a way.
  var imageRotation: Double = 0
  /// A number after the text, never running with it nor cut (V-45): the distance back to the route.
  var value: String?

  var body: some View {
    HStack(spacing: 6) {
      if let systemImage {
        Image(systemName: systemImage)
          .rotationEffect(.degrees(imageRotation))
          .foregroundStyle(imageColor)
      } else {
        ProgressView()
          .frame(width: 16, height: 16)
      }
      MarqueeText(text: text)
      Spacer(minLength: 0)
      if let value {
        Text(value)
          .monospacedDigit()
          .lineLimit(1)
          .fixedSize()
      }
    }
    .font(.system(size: 13, weight: .semibold))
    .foregroundStyle(.white)
    .padding(.horizontal, 10)
    // As thin as the turn's.
    .frame(height: 28)
    .background(color, in: RoundedRectangle(cornerRadius: 12))
    // A tap on it is of the notice, not of the map under it, where it dropped a pin; the turn's sign and panel let the
    // touches through.
    .onTapGesture {}
    // One element of the text: hidden, the symbol was still read by its own name ("Location North") before it.
    .accessibilityElement(children: .ignore)
    .accessibilityLabel([text, value].compactMap { $0 }.joined(separator: ", "))
  }
}

/// The route being planned, in the middle of the map, so that the wait is visible; cancel stops it.
struct PlanningPanel: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    WaitPanel(text: L("watch_route_calculating"), name: navigator.destination?.name, onCancel: navigator.cancel)
  }
}

/// Go waits for a recent position (review 9 P1-5): said over the planned route's map, with Cancel, as on Wear OS.
struct PositionWaitPanel: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    WaitPanel(text: L("watch_waiting_for_gps"), name: nil, onCancel: navigator.cancelWaitingForPosition)
      .overMap()
  }
}

private struct WaitPanel: View {
  let text: String
  let name: String?
  let onCancel: () -> Void

  var body: some View {
    VStack(spacing: 8) {
      ProgressView()
      MarqueeText(text: text)
        .font(.headline)
      if let name, !name.isEmpty {
        Text(name)
          .font(.footnote)
          .foregroundStyle(.secondary)
          .lineLimit(2)
          .multilineTextAlignment(.center)
      }
      Button(L("cancel"), role: .cancel, action: onCancel)
    }
    .padding(12)
    .background(.black.opacity(0.85), in: RoundedRectangle(cornerRadius: 16))
    .padding(.horizontal, 10)
  }
}

/// A workout without a route at the bottom of the map: its time, distance and heart rate.
struct WorkoutPanel: View {
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession

  /// One line, as thin as the navigation's.
  var body: some View {
    HStack(spacing: 6) {
      // No position for a while, or its first seconds (a pause not settled): not the user's stop. Whole on 40 mm,
      // before the distance.
      if navigator.isPositionLost || navigator.isPauseProvisional || navigator.isWaitingToResume {
        Label(L("watch_waiting_for_gps"), systemImage: "location.slash.fill")
          .font(.system(size: 13, weight: .semibold))
          .foregroundStyle(.orange)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
          .layoutPriority(1)
      } else if navigator.isPaused {
        // The time stands: the user's pause told apart from the automatic one, as on Wear OS.
        let isAuto = navigator.pause == .byItself
        Label(L(isAuto ? "watch_auto_pause" : "watch_paused"), systemImage: isAuto ? "pause.circle" : "pause.fill")
          .font(.system(size: 13, weight: .semibold))
          .foregroundStyle(.yellow)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
      } else if let start = navigator.startTime {
        Text(timerInterval: start ... .distantFuture, countsDown: false)
          .font(.system(size: 13, weight: .semibold, design: .rounded).monospacedDigit())
          .foregroundStyle(.yellow)
      }
      Text(WatchDistance(value: navigator.traveledDistance, unit: .meters).formatted)
        .opacity(navigator.isPositionLost ? 0.5 : 1)
      if let heartRate = workout.metrics.heartRate {
        Text("\(Image(systemName: "heart.fill"))\(Int(heartRate.rounded()))")
          .foregroundStyle(workout.color(ofHeartRate: heartRate))
      }
    }
    .font(.system(size: 11, design: .rounded).monospacedDigit())
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .padding(.horizontal, 10)
    .padding(.vertical, 4)
    .background(.black.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
  }
}

/// With the wrist down (Always On) no map is drawn: it would light many pixels and cost frames for a glance.
/// Only what to do next, light text on black: the next turn or the navigation's state, by the same guidance as
/// the bright screen, and what is left in minutes; recording, the minutes and the distance. Raising the wrist
/// shows the map and the details.
struct AlwaysOnScreen: View {
  @EnvironmentObject private var navigator: Navigator
  let details: WatchNavigationDetails?

  var body: some View {
    // The dimmed screen is drawn only on its timeline's dates, not on each change of the data.
    TimelineView(.periodic(from: navigator.startTime ?? .now, by: interval)) { context in
      VStack(spacing: 10) {
        if navigator.phase == .navigating {
          step
          Spacer(minLength: 0)
          summary(now: context.date)
        } else {
          Spacer(minLength: 0)
          summary(now: context.date)
          Spacer(minLength: 0)
        }
      }
    }
    .padding(.horizontal, 12)
    // Below the clock.
    .padding(.top, 44)
    .padding(.bottom, 12)
    .frame(maxWidth: .infinity, maxHeight: .infinity)
    .background(.black)
  }

  /// Seconds between the dates of the dimmed screen (our choice; watchOS draws it at most each second during a
  /// workout): each second when the next turn is near or the guidance tells a state, so that they show at once;
  /// otherwise every 10 s, as the distance changes little; recording, each minute (minutes only). A new interval
  /// takes effect with the next date.
  private var interval: TimeInterval {
    guard navigator.phase == .navigating else { return 60 }
    let isNear = details?.distanceToTurn.map { WatchPosition.isTurnNear($0.meters) } ?? false
    let tellsState = navigator.isRerouting || navigator.isRouteStarted || navigator.isStopReached
      || navigator.isWrongWay || navigator.isPositionLost || details?.distanceToRoute != nil
    return isNear || tellsState ? 1 : 10
  }

  /// As the panel at the top of the map, without the arrow back to the route: the compass is off.
  @ViewBuilder private var step: some View {
    if navigator.isRerouting {
      state(L("watch_rerouting"), "arrow.triangle.2.circlepath", .orange)
    } else if navigator.isPositionLost {
      state(L("watch_waiting_for_gps"), "location.slash.fill", .orange)
    } else if navigator.isRouteStarted {
      state(L("watch_route_start"), "flag.fill", .green)
    } else if navigator.isStopReached {
      state(L("watch_stop_reached"), "checkmark.circle.fill", .green)
    } else if navigator.isWrongWay {
      state(L("watch_turn_around"), "arrow.uturn.backward", .orange)
    } else if let details, let distance = details.distanceToRoute {
      state("\(L("watch_off_route")) · \(distance.formatted)", "exclamationmark.triangle.fill", .red)
    } else if let details, let distance = details.distanceToTurn {
      HStack(spacing: 10) {
        Image(systemName: details.turn.systemImage)
          .font(.system(size: 40, weight: .semibold))
          .foregroundStyle(Color.navigationPanel)
          .overlay(alignment: .bottomTrailing) {
            if let exit = details.roundaboutExit {
              Text("\(exit)")
                .font(.system(size: 13, weight: .bold))
                .offset(x: 5, y: 5)
            }
          }
        VStack(alignment: .leading, spacing: 0) {
          Text(distance.formatted)
            .font(.system(.title, design: .rounded).weight(.semibold))
          if let street = details.nextStreet {
            Text(street)
              .font(.footnote)
              .foregroundStyle(.secondary)
          }
        }
        .lineLimit(1)
        .minimumScaleFactor(0.6)
        Spacer(minLength: 0)
      }
    }
  }

  private func state(_ text: String, _ image: String, _ color: Color) -> some View {
    HStack(spacing: 8) {
      Image(systemName: image)
        .font(.title2)
      Text(text)
        .font(.headline)
        .lineLimit(2)
        .minimumScaleFactor(0.7)
      Spacer(minLength: 0)
    }
    .foregroundStyle(color)
  }

  /// Navigating, what is left: minutes and distance (to the start on the approach); recording, the minutes and
  /// the distance so far. Minutes only: nothing changes each second.
  private func summary(now: Date) -> some View {
    Group {
      if navigator.phase == .navigating, let details {
        HStack(spacing: 6) {
          if details.toStart == true {
            Text(L("watch_to_start"))
              .foregroundStyle(.green)
          } else {
            Image(systemName: "flag.checkered")
          }
          if let seconds = details.remainingTimeSeconds {
            Text(Duration.seconds(seconds).formattedForRoute)
          }
          if let remaining = details.remainingDistance {
            Text(remaining.formatted)
              .foregroundStyle(.secondary)
          }
        }
      } else if let start = navigator.startTime {
        HStack(spacing: 8) {
          Text(Duration.seconds(max(now.timeIntervalSince(start), 0)).formattedForRoute)
            .foregroundStyle(.yellow)
          Text(WatchDistance(value: navigator.traveledDistance, unit: .meters).formatted)
            .foregroundStyle(.secondary)
        }
      }
    }
    .font(.system(.title3, design: .rounded).weight(.semibold))
    .lineLimit(1)
    .minimumScaleFactor(0.7)
  }
}

/// Records the way without a route, as the phone's track recording, measured as a workout: a walk or a ride;
/// its start is kept to go back, and at the end the way may be saved as a track.
struct StartWorkoutScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      HStack {
        ForEach(WatchWorkoutKind.recorded, id: \.self) { kind in
          Button {
            navigator.rememberChosen(kind)
            app.startRecording(kind: kind)
          } label: {
            Image(systemName: kind.systemImage)
              .font(.title3)
              .frame(maxWidth: .infinity, minHeight: 36)
          }
          // A row with several buttons needs a style, or a tap triggers all of them.
          .buttonStyle(.bordered)
          .accessibilityLabel(kind.title)
        }
      }
      .listRowBackground(Color.clear)
      Text(L("watch_start_workout_hint"))
        .font(.footnote)
        .foregroundStyle(.secondary)
        .listRowBackground(Color.clear)
    }
    .navigationTitle(L("start_track_recording"))
  }
}

extension WatchWorkoutKind {
  /// What a recording is started as, in the menu's order, as on Wear OS.
  static let recorded: [WatchWorkoutKind] = [.walk, .ride]

  var systemImage: String {
    switch self {
    case .ride: "bicycle"
    default: "figure.walk"
    }
  }

  var title: String {
    switch self {
    // The way of travel, not the trails' layer ("Cycling routes").
    case .ride: L("routing_options_cycling")
    default: L("watch_workout_walk")
    }
  }
}

/// What is left of the route, as at the bottom of the phone's navigation screen.
struct RemainingView: View {
  let details: WatchNavigationDetails
  /// Of the workout of the navigation on the watch.
  var heartRate: Double?
  /// The heart's in its zone's color.
  var heartColor = Color.red
  /// Paused: told at the line's start, the automatic pause by its own sign.
  var isPaused = false
  var isAutoPause = false
  /// No position for a while: told instead of a stop, the distance dimmed as the last one known.
  var isPositionLost = false

  /// One line over a thin progress bar: the distance left, then the climbing and the heart rate while they fit.
  /// The time left and the arrival are on the metrics' first page, a tap away.
  var body: some View {
    VStack(spacing: 2) {
      ViewThatFits(in: .horizontal) {
        line(ascent: true, heart: true)
        line(ascent: false, heart: true)
        line(ascent: false, heart: false)
      }
      if let completion = details.completion {
        // Thinner than the system progress bar.
        Capsule()
          .fill(.white.opacity(0.25))
          .overlay(alignment: .leading) {
            GeometryReader { geometry in
              Capsule()
                .fill(.green)
                .frame(width: geometry.size.width * completion)
            }
          }
          .frame(height: 2)
      }
    }
    .lineLimit(1)
    .padding(.horizontal, 10)
    .padding(.vertical, 3)
    .background(.black.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
  }

  private func line(ascent showsAscent: Bool, heart showsHeart: Bool) -> some View {
    HStack(spacing: 6) {
      if isPositionLost {
        Image(systemName: "location.slash.fill")
          .foregroundStyle(.orange)
      } else if isPaused {
        Image(systemName: isAutoPause ? "pause.circle" : "pause.fill")
          .foregroundStyle(.yellow)
          .accessibilityLabel(L(isAutoPause ? "watch_auto_pause" : "watch_paused"))
      }
      // On the approach: what is left to the route's start, in the approach's green.
      if details.toStart == true {
        Text(L("watch_to_start"))
          .foregroundStyle(.green)
      }
      if let distance = details.remainingDistance {
        Text(distance.formatted)
          .font(.system(size: 13, weight: .semibold, design: .rounded))
          .opacity(isPositionLost ? 0.5 : 1)
      }
      // The climbing left, as outdoor apps show it.
      if showsAscent, let ascent = details.remainingAscent, ascent > 0 {
        Text("↗ \(Measurement.altitude(ascent))")
      }
      if showsHeart, let heartRate {
        HStack(spacing: 1) {
          Image(systemName: "heart.fill")
            .foregroundStyle(heartColor)
          Text("\(Int(heartRate.rounded()))")
        }
      }
    }
    .font(.system(size: 11, design: .rounded).monospacedDigit())
    .fixedSize()
  }
}

/// The built route before the start: its length and time, opening its overview, start and cancel.
struct RoutePreview: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    Button(role: .cancel, action: navigator.cancel) {
      Image(systemName: "xmark")
    }
    Button {
      app.path.append(.routeOverview)
    } label: {
      VStack(spacing: 0) {
        Text(WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted)
          .font(.headline)
        if let elevation = navigator.elevation {
          Text("↗ \(Measurement.altitude(elevation.ascent))")
            .font(.caption2)
            .foregroundStyle(.secondary)
        } else if navigator.destination?.type != .ruler {
          Text(Duration.seconds(navigator.timeSeconds).formattedForRoute)
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      .padding(.horizontal, 8)
      .padding(.vertical, 4)
      .background(.black.opacity(0.75), in: Capsule())
    }
    .buttonStyle(.plain)
    // The way of travel the route is built for, in green: it starts the guidance. The ruler only measures.
    let type = navigator.destination?.type ?? navigator.preferredType
    Button(action: navigator.start) {
      Image(systemName: type.systemImage)
    }
    .tint(type.isNavigable ? .green : .gray)
    .disabled(!type.isNavigable)
    .accessibilityLabel(L("p2p_start"))
    .mainAction(app.path.isEmpty && type.isNavigable)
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
    .navigationTitle(L("watch_maps_needed"))
  }
}

/// Rows of maps to download with a button for all of them.
struct MissingMapsSection: View {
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
          .tint(.green)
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

/// A map: its name and size, its progress while it downloads.
struct MapDownloadRow: View {
  let node: WatchCatalogNode
  @EnvironmentObject private var downloader: MapDownloader

  var body: some View {
    VStack(alignment: .leading, spacing: 2) {
      MarqueeText(text: node.name)
      switch downloader.states[node.nodeId] {
      case .downloading(let progress):
        ProgressView(value: progress)
          .tint(.green)
      case .checking:
        ProgressView(value: 1)
          .tint(.green)
      default:
        Text(node.sizeBytes.formatted(.byteCount(style: .file)))
          .font(.footnote)
          .foregroundStyle(.secondary)
      }
    }
  }
}

/// The route before the start, as the phone's route planning: the way of travel, time, length and heights,
/// the points from the start through the stops to the finish, and the start of the guidance.
struct RouteOverviewScreen: View {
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
      }
      .listRowBackground(Color.clear)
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
            .foregroundStyle(.black)
            .listRowBackground(Capsule().fill(.green).opacity(isBuilding ? 0.4 : 1))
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
              .foregroundStyle(.green)
          }
          Button(marquee: L("watch_from_start")) { navigator.followFromStart() }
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
              MarqueeText(text: L("watch_approach_in_workout_hint"))
                .font(.caption2)
                .foregroundStyle(.secondary)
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
              .foregroundStyle(.orange)
          }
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
        Button(marquee: L("cancel"), role: .cancel) {
          app.path.removeAll()
          navigator.cancel()
        }
      }
    }
    .navigationTitle(navigator.destination?.name ?? L("p2p_from_here"))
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
        Text(WatchDistance(value: navigator.approachDistanceMeters, unit: .meters).formatted + " • "
          + Duration.seconds(navigator.approachTimeSeconds).formattedForRoute)
          .font(.footnote)
          .foregroundStyle(.secondary)
      }
    } icon: {
      Image(systemName: "point.topleft.down.to.point.bottomright.curvepath")
        .foregroundStyle(.green)
    }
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
        HStack(spacing: 4) {
          Text(Duration.seconds(navigator.timeSeconds).formattedForRoute)
            .font(.title3.weight(.semibold))
          Text("• " + WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted)
            .foregroundStyle(.secondary)
        }
        // The arrival after the approach too, with the user's rests; "+1" on the next day.
        let arrival = Date.now.addingTimeInterval(navigator.arrivalSeconds)
        Text(arrival, style: .time) + Text(Navigator.arrivalDayMark(arrival: arrival, now: .now))
          .font(.footnote)
          .foregroundStyle(.secondary)
        // As planning a hike: the finish after the sunset or in the dark, with the sunset's time.
        if let warning = navigator.daylightWarning {
          Label(warning.text, systemImage: "sun.horizon.fill")
            .font(.footnote)
            .foregroundStyle(warning.color)
            .lineLimit(2)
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
      MarqueeLabel(navigator.startPoint?.name ?? L("p2p_your_location"),
                   systemImage: navigator.startPoint == nil ? "location.fill" : "a.circle.fill")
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
        .foregroundStyle(.blue)
      }
    }
  }

  /// A red bin, as every removal in the app.
  private func removeButton(_ action: @escaping () -> Void) -> some View {
    Button(action: action) {
      Image(systemName: "trash")
        .font(.footnote)
        .foregroundStyle(.red)
    }
    .buttonStyle(.plain)
    .accessibilityLabel(L("delete"))
  }
}

/// The ways of travel the watch routes, as the phone's tabs over its route planning.
struct TypePicker: View {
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
            .foregroundStyle(type == selected ? Color.blue : .secondary)
            .background(type == selected ? Color.white.opacity(0.2) : Color.clear, in: Capsule())
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(type.title)
        .accessibilityAddTraits(type == selected ? .isSelected : [])
      }
    }
    .padding(3)
    .background(Color.white.opacity(0.08), in: Capsule())
  }
}

/// The elevation chart with the ascent, descent and the lowest and highest points, as on the phone. The line is
/// colored by how steep it is for the way of travel; a blue mark shows the position on a route or the tapped
/// point of a trail. Two taps on the chart put the points A (orange) and B (white) to measure how far and how
/// much up and down it is between them; a third tap starts again, a tap at a point removes both.
struct ElevationView: View {
  let elevation: WatchElevation
  /// Meters from the start; the trail's tapped point by default.
  var mark: Double?
  /// For the steepness of the line.
  var type = WatchRouteType.pedestrian
  /// The totals (length, ascent, descent, lowest, highest), as planning a way and after it; while on it only the
  /// chart, a tap on it telling of its point.
  var showsTotals = true

  @State private var pointA: Double?
  @State private var pointB: Double?

  private struct Point: Identifiable {
    var id: Int
    var distance: Double
    var altitude: Double
  }

  /// From easy to hard, as the trails' difficulty dots.
  static let slopeColors: [Color] = [.green, Color(red: 0.6, green: 0.85, blue: 0.2), .yellow, .orange, .red]

  var body: some View {
    let points = zip(elevation.distances, elevation.altitudes).enumerated().map { index, pair in
      Point(id: index, distance: pair.0.doubleValue, altitude: pair.1.doubleValue)
    }
    VStack(alignment: .leading, spacing: 6) {
      if showsTotals {
        header
      }
      chart(points)
      if showsTotals {
        Grid(alignment: .leading, horizontalSpacing: 10, verticalSpacing: 2) {
          GridRow {
            value(L("elevation_profile_ascent"), "arrow.up.right", elevation.ascent)
            value(L("elevation_profile_descent"), "arrow.down.right", elevation.descent)
          }
          GridRow {
            value(L("elevation_profile_min_elevation"), "arrow.down.to.line", elevation.minAltitude)
            value(L("elevation_profile_max_elevation"), "arrow.up.to.line", elevation.maxAltitude)
          }
        }
      }
    }
  }

  private var markDistance: Double? {
    mark ?? elevation.entryDistance?.doubleValue
  }

  /// How hard the way is for its activity, as the trails' dots.
  static func difficultyColor(_ elevation: WatchElevation, type: WatchRouteType) -> Color? {
    let grade = type == .bicycle ? elevation.cyclingGrade : elevation.hikingGrade
    return grade > 0 ? slopeColors[min(grade, slopeColors.count) - 1] : nil
  }

  /// The way's length with its difficulty, its ascent and descent.
  private var header: some View {
    HStack(spacing: 4) {
      if let color = Self.difficultyColor(elevation, type: type) {
        Circle()
          .fill(color)
          .frame(width: 7, height: 7)
      }
      if let length = elevation.distances.last?.doubleValue {
        Text(WatchDistance(value: length, unit: .meters).formatted)
          .fixedSize()
      }
      Text("· ↗ \(Measurement.altitude(elevation.ascent)) ↘ \(Measurement.altitude(elevation.descent))")
        .foregroundStyle(.secondary)
    }
    .font(.caption2)
    .lineLimit(1)
    .minimumScaleFactor(0.7)
  }

  /// A small label on the chart.
  private static func tip(_ text: String, _ color: Color) -> some View {
    Text(text)
      .font(.system(size: 11, weight: .semibold))
      .foregroundStyle(color)
      .lineLimit(1)
      .fixedSize()
      .padding(.horizontal, 4)
      .padding(.vertical, 1)
      .background(.black.opacity(0.75), in: Capsule())
  }

  /// While on the way, of a tapped point: its height and where it is on the way; ahead, how far and how much up
  /// from the position.
  private func pointTip(_ point: Point, of points: [Point]) -> some View {
    VStack(spacing: 0) {
      Text("\(Measurement.altitude(Int(point.altitude.rounded()))) · \(WatchDistance(value: point.distance, unit: .meters).formatted)")
      if let mark, point.distance > mark {
        let (up, _) = Self.climbs(from: mark, to: point.distance, of: points)
        Text("→ \(WatchDistance(value: point.distance - mark, unit: .meters).formatted)  ↗ \(Measurement.altitude(up))")
          .foregroundStyle(.secondary)
      }
    }
    .font(.system(size: 11, weight: .semibold).monospacedDigit())
    .foregroundStyle(.white)
    .lineLimit(1)
    .fixedSize()
    .padding(.horizontal, 5)
    .padding(.vertical, 2)
    .background(.black.opacity(0.8), in: RoundedRectangle(cornerRadius: 6))
  }

  /// Up and down along the way between two points, in the way's direction whichever was tapped first.
  private static func climbs(from a: Double, to b: Double, of points: [Point]) -> (Int, Int) {
    let low = min(a, b), high = max(a, b)
    var heights = [altitude(at: low, of: points)].compactMap { $0 }
    heights += points.filter { $0.distance > low && $0.distance < high }.map(\.altitude)
    heights += [altitude(at: high, of: points)].compactMap { $0 }
    var up = 0.0, down = 0.0
    for (from, to) in zip(heights, heights.dropFirst()) {
      if to > from {
        up += to - from
      } else {
        down += from - to
      }
    }
    return (Int(up.rounded()), Int(down.rounded()))
  }

  /// The line's colors along the way by how steep it is, the grade taken over a stretch around each point so
  /// that noise in the heights does not flicker.
  private func slopeGradient(_ points: [Point]) -> LinearGradient {
    let total = points.last?.distance ?? 0
    guard total > 0 else {
      return LinearGradient(colors: [Self.slopeColors[0]], startPoint: .leading, endPoint: .trailing)
    }
    let half = max(total / 80, 50)
    let stops = points.map { point in
      let from = max(point.distance - half, 0), to = min(point.distance + half, total)
      let rise = (Self.altitude(at: to, of: points) ?? point.altitude) - (Self.altitude(at: from, of: points) ?? point.altitude)
      let grade = to > from ? rise / (to - from) : 0
      let slope = type == .bicycle ? WatchElevation.cyclingSlopeGrade(grade) : WatchElevation.hikingSlopeGrade(grade)
      return Gradient.Stop(color: Self.slopeColors[min(max(slope, 1), Self.slopeColors.count) - 1],
                           location: point.distance / total)
    }
    return LinearGradient(stops: stops, startPoint: .leading, endPoint: .trailing)
  }

  private func chart(_ points: [Point]) -> some View {
    // Some room above and below, and a flat track does not look steep.
    let padding = max(Double(elevation.maxAltitude - elevation.minAltitude) * 0.1, 10)
    let low = Double(elevation.minAltitude) - padding
    let high = Double(elevation.maxAltitude) + padding
    func point(_ distance: Double?, id: Int) -> Point? {
      distance.flatMap { distance in Self.altitude(at: distance, of: points).map { Point(id: id, distance: distance, altitude: $0) } }
    }
    let markPoint = point(markDistance, id: -1)
    let points2 = [(point(pointA, id: -2), Color.orange), (point(pointB, id: -3), Color.white)]
    let gradient = slopeGradient(points)
    return Chart {
      // One line, colored along the way by steepness, and a fill under it.
      ForEach(points) { point in
        AreaMark(x: .value("distance", point.distance), yStart: .value("low", low),
                 yEnd: .value("altitude", point.altitude))
          .foregroundStyle(.linearGradient(colors: [.white.opacity(0.25), .white.opacity(0.03)], startPoint: .top,
                                           endPoint: .bottom))
          .interpolationMethod(.monotone)
      }
      ForEach(points) { point in
        LineMark(x: .value("distance", point.distance), y: .value("altitude", point.altitude))
          .foregroundStyle(gradient)
          .lineStyle(StrokeStyle(lineWidth: 2.5, lineCap: .round, lineJoin: .round))
          .interpolationMethod(.monotone)
      }
      if let markPoint {
        RuleMark(x: .value("distance", markPoint.distance))
          .foregroundStyle(.blue.opacity(0.6))
          .lineStyle(StrokeStyle(lineWidth: 1))
        PointMark(x: .value("distance", markPoint.distance), y: .value("altitude", markPoint.altitude))
          .foregroundStyle(.blue)
          .symbolSize(40)
      }
      ForEach(points2.compactMap { pair in pair.0.map { ($0, pair.1) } }, id: \.0.id) { point, color in
        RuleMark(x: .value("distance", point.distance))
          .foregroundStyle(color.opacity(0.7))
          .lineStyle(StrokeStyle(lineWidth: 1))
        PointMark(x: .value("distance", point.distance), y: .value("altitude", point.altitude))
          .foregroundStyle(color)
          .symbolSize(30)
          .annotation(position: .top, spacing: 2,
                      overflowResolution: .init(x: .fit(to: .chart), y: .fit(to: .chart))) {
            if showsTotals {
              Self.tip(Measurement.altitude(Int(point.altitude.rounded())), color)
            } else {
              pointTip(point, of: points)
            }
          }
      }
      // Between A and B along the bottom, in place of the distance labels: how far, and how much up and
      // down along the way.
      if let pointA, let pointB {
        let (up, down) = Self.climbs(from: pointA, to: pointB, of: points)
        RuleMark(xStart: .value("A", min(pointA, pointB)), xEnd: .value("B", max(pointA, pointB)),
                 y: .value("bottom", low))
          .foregroundStyle(.white.opacity(0.8))
          .lineStyle(StrokeStyle(lineWidth: 2, lineCap: .round))
          .annotation(position: .bottom, spacing: 1,
                      overflowResolution: .init(x: .fit(to: .chart), y: .disabled)) {
            Self.tip("↔ \(WatchDistance(value: abs(pointB - pointA), unit: .meters).formatted)  ↗ \(Measurement.altitude(up)) ↘ \(Measurement.altitude(down))",
                     .white)
          }
      }
    }
    .chartOverlay { proxy in
      GeometryReader { geometry in
        Rectangle()
          .fill(.clear)
          .contentShape(Rectangle())
          .onTapGesture { location in
            guard let plot = proxy.plotFrame else { return }
            let x = location.x - geometry[plot].origin.x
            let near = [pointA, pointB].compactMap { $0 }.contains { shown in
              proxy.position(forX: shown).map { abs($0 - x) < 12 } ?? false
            }
            // A tap at a point removes both; otherwise A, then B, then A again.
            if near {
              pointA = nil
              pointB = nil
              return
            }
            let distance = proxy.value(atX: x, as: Double.self).map { max($0, 0) }
            // While on the way one point at a time, told by its tip.
            if !showsTotals || pointA == nil || pointB != nil {
              pointA = distance
              pointB = nil
            } else {
              pointB = distance
            }
          }
      }
    }
    .chartYScale(domain: low ... high)
    .chartXScale(domain: 0 ... max(points.last?.distance ?? 1, 1))
    .chartXAxis {
      AxisMarks(values: .automatic(desiredCount: 3)) { value in
        AxisGridLine()
        AxisValueLabel {
          if let meters = value.as(Double.self) {
            // Kept, not removed, under the measure: its room stays and the chart does not move.
            Text(WatchDistance(value: meters, unit: .meters).formatted)
              .opacity(pointA != nil && pointB != nil ? 0 : 1)
          }
        }
      }
    }
    .chartYAxis {
      AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) { value in
        AxisGridLine()
        AxisValueLabel {
          if let meters = value.as(Double.self) {
            Text("\(Int(meters))")
          }
        }
      }
    }
    .frame(height: showsTotals ? 100 : 130)
  }

  /// Interpolated between the chart's points.
  private static func altitude(at distance: Double, of points: [Point]) -> Double? {
    guard let first = points.first, let last = points.last else { return nil }
    guard distance > first.distance else { return first.altitude }
    guard distance < last.distance else { return last.altitude }
    guard let next = points.firstIndex(where: { $0.distance >= distance }), next > 0 else { return nil }
    let from = points[next - 1], to = points[next]
    let span = to.distance - from.distance
    return span > 0 ? from.altitude + (to.altitude - from.altitude) * (distance - from.distance) / span : to.altitude
  }

  private func value(_ title: String, _ image: String, _ meters: Int) -> some View {
    VStack(alignment: .leading, spacing: 0) {
      // One size for all four, not each shrunk on its own.
      Text(title)
        .font(.system(size: 9))
        .foregroundStyle(.secondary)
        .fixedSize()
      Label(Measurement.altitude(meters), systemImage: image)
        .font(.system(size: 12))
        .fixedSize()
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
  }
}

/// The workout's metrics in the summary's look, a screen at a time (the crown or a swipe): pages of four tiles
/// (two larger with the large font setting) set by the kind of workout (wearable::workout_metrics), a tile
/// changed by holding it; navigating, a page of what is left of the route; the elevation chart (the route's,
/// colored by its grades, or the heights done) and the heart rate chart in the zones' colors, each a page; the
/// controls last.
struct NavigationStatsScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var workout: WorkoutSession
  @EnvironmentObject private var model: MapModel
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @State private var changing: MetricToChange?
  /// Grows when the user changes a field: the kept pages are read again.
  @State private var changes = 0
  /// The page shown, kept across the screen's updates each second.
  @State private var page = 0

  private static let aheadPage = 99
  private static let elevationPage = 100
  private static let heartRatePage = 101
  private static let controlsPage = 102

  private var kind: WatchWorkoutKind { navigator.workoutKind }
  private var isNavigating: Bool { navigator.phase == .navigating }

  /// The pages kept for the kind and whether navigating, or its defaults.
  private var pages: [[WatchMetric]] {
    _ = changes
    let kept = UserDefaults.standard.string(forKey: MetricPagesKey.key(kind: kind, navigating: isNavigating))
      .flatMap { WatchMetrics.pages(from: $0, kind: kind, navigating: isNavigating) }
    let numbers = kept ?? WatchMetrics.defaultPages(kind: kind, navigating: isNavigating)
    return (model.largeFont ? WatchMetrics.largeType(numbers) : numbers)
      .map { $0.compactMap { WatchMetric(rawValue: $0.intValue) } }
  }

  /// The pages in the core's order, the same as on Wear OS (wearable::screen::GetPages): what lies ahead right after
  /// the first fields, as wanted at a stop; the controls next.
  private var pageOrder: [WatchPage] {
    WatchLists.pages(hasAhead: isNavigating && !navigator.upcomingAhead.isEmpty,
                     hasMoreFields: pages.count > 1,
                     hasElevation: (isNavigating && navigator.elevation != nil)
                       || navigator.samples.filter { $0.altitude != nil }.count > 1,
                     hasHeartRate: navigator.samples.contains { $0.heartRate != nil },
                     hasControls: !isLuminanceReduced)
      .compactMap { WatchPage(rawValue: $0.intValue) }
  }

  var body: some View {
    TabView(selection: $page) {
      ForEach(pageOrder, id: \.self) { page in
        switch page {
        case .fields: fieldsPage(0)
        case .ahead: aheadPage
        case .controls: controlsPage
        case .moreFields:
          ForEach(1 ..< pages.count, id: \.self) { fieldsPage($0) }
        case .elevation: elevationPage
        case .heartRate: heartRatePage
        @unknown default: EmptyView()
        }
      }
    }
    .tabViewStyle(.verticalPage)
    .navigationTitle(navigator.destination?.name ?? L("watch_workout"))
    .sheet(item: $changing) { change in
      MetricChoices(choices: choices(replacing: change.metric)) { metric in
        replace(change.metric, with: metric)
        changing = nil
      }
    }
    .onChange(of: navigator.activity == nil) { _, ended in
      if ended {
        app.path.removeAll { $0 == .navigationStats }
      }
    }
  }

  /// A page of fields; each second while the wrist is up, each minute with it down. Under the first, once, how to
  /// change them, as on Wear OS.
  private func fieldsPage(_ index: Int) -> some View {
    let page = pages[index]
    return VStack(spacing: 2) {
      TimelineView(.periodic(from: navigator.startTime ?? .now, by: isLuminanceReduced ? 60 : 1)) { context in
        MetricTiles(values: page.map { value(of: $0, now: context.date) }, isLarge: model.largeFont) { field in
          changing = MetricToChange(metric: page[field])
        }
      }
      if index == 0, !isLuminanceReduced {
        MarqueeText(text: L("watch_metrics_hint"))
          .font(.system(size: 11))
          .foregroundStyle(.secondary)
      }
    }
    .tag(index)
  }

  /// What lies ahead: the places, the stops and the finish with the way to each. One screen without scrolling on any
  /// watch: as many of the next water, toilets and two sights as fit, the title opening them all.
  private var aheadPage: some View {
    GeometryReader { geometry in
      VStack(alignment: .leading, spacing: AheadRow.spacing) {
        Button { app.path.append(.ahead) } label: {
          HStack(spacing: 4) {
            Text(L("watch_ahead"))
            Image(systemName: "chevron.forward")
          }
          .font(.system(size: 14, weight: .semibold))
          .foregroundStyle(.green)
          .frame(maxWidth: .infinity, minHeight: AheadRow.titleHeight, alignment: .leading)
          .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        let fitting = Int((geometry.size.height - AheadRow.titleHeight) / (AheadRow.height + AheadRow.spacing))
        ForEach(navigator.aheadHighlights(count: max(fitting, 1)), id: \.routeMeters) { point in
          AheadRow(point: point, way: navigator.way(to: point), stopName: navigator.stopName(of: point))
        }
      }
    }
    .tag(Self.aheadPage)
  }

  @ViewBuilder private var elevationPage: some View {
    if isNavigating, let elevation = navigator.elevation {
      ChartCard(title: L("watch_elevation"), image: "mountain.2.fill", color: .orange) {
        ElevationView(elevation: elevation, mark: navigator.passedMeters,
                      type: navigator.destination?.type ?? .pedestrian, showsTotals: false)
      }
      .tag(Self.elevationPage)
    } else {
      ChartCard(title: L("watch_elevation"), image: "mountain.2.fill", color: .green) {
        WorkoutAltitudeChart(samples: navigator.samples)
          .equatable()
      }
      .tag(Self.elevationPage)
    }
  }

  private var heartRatePage: some View {
    ChartCard(title: L("watch_heart_rate"), image: "heart.fill", color: .red) {
      WorkoutHeartRateChart(samples: navigator.samples, average: workout.metrics.averageHeartRate,
                            maximum: workout.metrics.maxHeartRate, maxHeartRate: workout.maxHeartRate ?? 0)
        .equatable()
    }
    .tag(Self.heartRatePage)
  }

  private var controlsPage: some View {
    ScrollView {
      VStack(spacing: 8) {
        NavigationControls()
        healthAccess
      }
    }
    // A lap by hand is taken here, away from the map's banner: told here too, at the top wherever the page is scrolled,
    // not under the controls out of sight. The buttons under it still take their taps.
    .overlay(alignment: .top) {
      if let lap = navigator.lapNotice {
        LapPanel(lap: lap)
          .padding(.horizontal, 6)
          .allowsHitTesting(false)
      }
    }
    .tag(Self.controlsPage)
  }

  /// Not measured: asked again while the system can ask, else where the access is changed.
  @ViewBuilder private var healthAccess: some View {
    if !workout.isMeasuring, !workout.isEndedBySystem {
      if workout.canAskHealth {
        Button(action: workout.askHealth) {
          MarqueeLabel(L("watch_health_allow"), systemImage: "heart.fill")
        }
        .tint(.red)
      } else {
        Text(L("watch_health_hint"))
          .font(.system(size: 11))
          .foregroundStyle(.secondary)
      }
    }
  }

  /// What a field may become: the catalog's for the kind, without what the pages already show.
  private func choices(replacing metric: WatchMetric) -> [WatchMetric] {
    let shown = Set(pages.joined())
    return WatchMetrics.choices(kind: kind, navigating: isNavigating)
      .compactMap { WatchMetric(rawValue: $0.intValue) }
      .filter { $0 == metric || !shown.contains($0) }
  }

  /// The field changed in the kept pages, whichever type size shows them.
  private func replace(_ old: WatchMetric, with new: WatchMetric) {
    let key = MetricPagesKey.key(kind: kind, navigating: isNavigating)
    var numbers = UserDefaults.standard.string(forKey: key)
      .flatMap { WatchMetrics.pages(from: $0, kind: kind, navigating: isNavigating) }
      ?? WatchMetrics.defaultPages(kind: kind, navigating: isNavigating)
    numbers = numbers.map { $0.map { $0.intValue == old.rawValue ? NSNumber(value: new.rawValue) : $0 } }
    UserDefaults.standard.set(WatchMetrics.string(from: numbers), forKey: key)
    changes += 1
  }

  private func value(of metric: WatchMetric, now: Date) -> MetricValue {
    let elapsed = navigator.elapsedSeconds(at: now)
    let distance = navigator.traveledDistance
    let details = navigator.details
    let metrics = workout.metrics
    switch metric {
    case .elapsedTime:
      return MetricValue(metric.title, "stopwatch", .yellow, isLuminanceReduced
        ? Duration.seconds(elapsed).formattedForRoute
        : Duration.seconds(elapsed).formatted(.time(pattern: elapsed >= 3600 ? .hourMinuteSecond : .minuteSecond)))
    case .distance:
      return MetricValue(metric.title, "point.topleft.down.to.point.bottomright.curvepath", .green,
                         WatchDistance(value: distance, unit: .meters).formatted)
    case .currentPace:
      return MetricValue(metric.title, "timer", .cyan, navigator.currentSpeed.flatMap {
        WorkoutSummaryScreen.pace(distance: $0 * 60, duration: 60)
      } ?? "–")
    case .averagePace:
      return MetricValue(metric.title, "timer", .cyan, navigator.averageSpeed(at: now).flatMap {
        WorkoutSummaryScreen.pace(distance: $0 * 60, duration: 60)
      } ?? "–")
    case .currentSpeed:
      return MetricValue(metric.title, "speedometer", .cyan, navigator.currentSpeed.map(Measurement.speed) ?? "–")
    case .averageSpeed:
      return MetricValue(metric.title, "speedometer", .cyan,
                         navigator.averageSpeed(at: now).map(Measurement.speed) ?? "–")
    case .heartRate:
      return MetricValue(metric.title, "heart.fill", metrics.heartRate.map(workout.color(ofHeartRate:)) ?? .red,
                         metrics.heartRate.map { "\(Int($0.rounded()))" } ?? "–")
    case .heartRateZone:
      let zone = metrics.heartRate.flatMap { rate in
        workout.maxHeartRate.map { WatchMetrics.zone(heartRate: rate, maxHeartRate: $0) }
      } ?? 0
      return MetricValue(metric.title, "heart.circle", metrics.heartRate.map(workout.color(ofHeartRate:)) ?? .red,
                         zone > 0 ? "Z\(zone)" : "–")
    case .ascent:
      return MetricValue(metric.title, "arrow.up.right", .orange,
                         navigator.climbs.map { Measurement.altitude($0.ascent) } ?? "–")
    case .altitude:
      return MetricValue(metric.title, "mountain.2.fill", .orange,
                         navigator.currentAltitude.map { Measurement.altitude(Int($0.rounded())) } ?? "–")
    case .energy:
      return MetricValue(metric.title, "flame.fill", .pink, navigator.energyKcal.map(Measurement.energy) ?? "–")
    case .steps:
      return MetricValue(metric.title, "shoeprints.fill", .orange, metrics.steps.map { $0.formatted() } ?? "–")
    // On the approach both count the way to the route's start, and say so (G7); the arrival is the whole way's.
    case .remainingDistance:
      return MetricValue(details?.toStart == true ? L("watch_to_start") : metric.title, "flag.checkered", .white,
                         details?.remainingDistance?.formatted ?? "–")
    case .remainingTime:
      return MetricValue(details?.toStart == true ? L("watch_to_start") : metric.title, "hourglass", .white,
                         details?.remainingTimeSeconds.map { Duration.seconds($0).formattedForRoute } ?? "–")
    case .arrival:
      // The watch's own arrival with the rests, else the phone's while its route is shown; "+1" on the next day.
      let phone = navigator.phase == .idle && app.isShowingPhoneRoute ? app.phone.details : nil
      return MetricValue(metric.title, "clock", .white, navigator.shownArrivalSeconds(phone: phone).map {
        let arrival = now.addingTimeInterval($0)
        return arrival.formatted(date: .omitted, time: .shortened) + Navigator.arrivalDayMark(arrival: arrival, now: now)
      } ?? "–")
    case .clockTime:
      return MetricValue(metric.title, "clock", .white, now.formatted(date: .omitted, time: .shortened))
    case .timeToSunset:
      let seconds = navigator.position.flatMap { WatchDaylight.secondsToSunset(at: $0, now: Navigator.now)?.doubleValue }
      return MetricValue(metric.title, "sun.horizon.fill", .orange,
                         seconds.map { Duration.seconds($0).formattedForRoute } ?? "–")
    @unknown default:
      return MetricValue("", "questionmark", .white, "–")
    }
  }
}

/// Where the kept pages of each kind of workout are.
private enum MetricPagesKey {
  static func key(kind: WatchWorkoutKind, navigating: Bool) -> String {
    "WatchMetricPages.\(kind.rawValue).\(navigating ? 1 : 0)"
  }
}

/// A field to change, held by the user.
private struct MetricToChange: Identifiable {
  let metric: WatchMetric
  var id: Int { metric.rawValue }
}

/// A field's title, its sign and color, and its value as shown.
struct MetricValue {
  let title: String
  let image: String
  let color: Color
  let text: String

  init(_ title: String, _ image: String, _ color: Color, _ text: String) {
    self.title = title
    self.image = image
    self.color = color
    self.text = text
  }
}

/// All that lies ahead on the route, from the position to the finish.
struct AheadScreen: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    ScrollView {
      VStack(spacing: 4) {
        ForEach(navigator.upcomingAhead, id: \.routeMeters) { point in
          AheadRow(point: point, way: navigator.way(to: point), stopName: navigator.stopName(of: point))
        }
      }
    }
    .navigationTitle(L("watch_ahead"))
  }
}

extension Navigator {
  /// What lies ahead of the position; a place just passed stays a few steps.
  var upcomingAhead: [WatchAheadPoint] {
    let passed = passedMeters ?? 0
    return ahead.filter { $0.routeMeters >= passed - 20 }
  }

  /// What matters most on the way, as the outdoor apps put first (our choice), as many as fit: the next water,
  /// toilets and two sights, in this order of importance, else the next stop or the finish; shown in their order
  /// along the route.
  func aheadHighlights(count: Int) -> [WatchAheadPoint] {
    let upcoming = upcomingAhead
    let sights: Set<WatchAheadKind> = [.viewpoint, .peak, .hut, .shelter, .mark]
    var picked = [upcoming.first { $0.kind == .water }, upcoming.first { $0.kind == .toilets }].compactMap { $0 }
    picked += upcoming.filter { sights.contains($0.kind) }.prefix(2)
    if picked.isEmpty, let next = upcoming.first(where: { $0.kind == .stop || $0.kind == .finish }) {
      picked = [next]
    }
    return picked.prefix(count).sorted { $0.routeMeters < $1.routeMeters }
  }

  /// A stop's name, as the route's planning named it; the finish's is the destination's.
  func stopName(of point: WatchAheadPoint) -> String? {
    switch point.kind {
    case .stop:
      let location = CLLocation(latitude: point.coordinate.latitude, longitude: point.coordinate.longitude)
      let distance = { (stop: Stop) in
        CLLocation(latitude: stop.coordinate.latitude, longitude: stop.coordinate.longitude).distance(from: location)
      }
      return stops.min { distance($0) < distance($1) }?.name
    case .finish: return destination?.name
    default: return nil
    }
  }
}

/// A place ahead as a tile: its sign in its kind's color, its name or kind, and the way to it: distance, time
/// and climbing.
private struct AheadRow: View {
  @EnvironmentObject private var app: AppModel
  let point: WatchAheadPoint
  let way: (meters: Double, seconds: Double, ascent: Double)?
  let stopName: String?

  /// Fixed, so that a page knows how many fit on its watch.
  static let height: CGFloat = 36
  static let titleHeight: CGFloat = 20
  static let spacing: CGFloat = 3

  /// A tap shows it on the map.
  var body: some View {
    Button {
      app.show(point.coordinate)
    } label: {
      row
    }
    .buttonStyle(.plain)
  }

  private var row: some View {
    HStack(spacing: 6) {
      Image(systemName: point.kind.image)
        .font(.system(size: 14, weight: .semibold))
        .foregroundStyle(point.kind.color)
        .frame(width: 20)
      VStack(alignment: .leading, spacing: 0) {
        MarqueeText(text: point.title(stopName: stopName))
          .font(.system(size: 14, weight: .semibold))
        if let way {
          HStack(spacing: 6) {
            Text(WatchDistance(value: max(way.meters, 0), unit: .meters).formatted)
            Text(Duration.seconds(way.seconds).formattedForRoute)
            if way.ascent >= 1 {
              Text("↗ \(Measurement.altitude(Int(way.ascent.rounded())))")
            }
          }
          .font(.system(size: 11, design: .rounded).monospacedDigit())
          .foregroundStyle(.secondary)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
        }
      }
      Spacer(minLength: 0)
    }
    .padding(.horizontal, 8)
    .frame(height: Self.height)
    .background(Color.white.opacity(0.12), in: RoundedRectangle(cornerRadius: 10))
  }
}

/// The finish close to the sunset (within the estimate's margin), after it or in the dark: its words and color.
struct DaylightWarning: Equatable {
  let light: WatchArrivalLight
  let sunset: Date?

  var text: String {
    let words = switch light {
    case .afterDark: L("watch_arrival_after_dark")
    case .nearSunset: L("watch_arrival_near_sunset")
    default: L("watch_arrival_after_sunset")
    }
    guard let sunset else { return words }
    return "\(words) · \(L("watch_sunset")) \(sunset.formatted(date: .omitted, time: .shortened))"
  }

  var color: Color {
    light == .afterDark ? .red : .orange
  }
}

extension WatchAheadKind {
  var image: String {
    switch self {
    case .water: "drop.fill"
    case .toilets: "toilet.fill"
    case .shelter: "tent.fill"
    case .hut: "house.lodge.fill"
    case .viewpoint: "binoculars.fill"
    case .peak: "mountain.2.fill"
    case .mark: "bookmark.fill"
    case .stop: "mappin.circle.fill"
    case .finish: "flag.checkered"
    @unknown default: "mappin"
    }
  }

  var color: Color {
    switch self {
    case .water: .cyan
    case .toilets: .blue
    case .shelter, .hut: .brown
    case .viewpoint: .purple
    case .peak: .orange
    case .mark: .red
    case .stop: .orange
    case .finish: .green
    @unknown default: .white
    }
  }

  /// The kind's name, the map's type names where it is one.
  var title: String {
    let type = { (key: String) in NSLocalizedString(key, tableName: "LocalizableTypes", comment: "") }
    switch self {
    case .water: return type("type.amenity.drinking_water")
    case .toilets: return type("type.amenity.toilets")
    case .shelter: return type("type.amenity.shelter")
    case .hut: return type("type.tourism.wilderness_hut")
    case .viewpoint: return type("type.tourism.viewpoint")
    case .peak: return type("type.natural.peak")
    case .mark: return L("core_my_places")
    case .stop: return L("watch_stop")
    case .finish: return L("watch_finish")
    @unknown default: return ""
    }
  }
}

extension WatchAheadPoint {
  /// Its own name, the stop's or the destination's, else its kind's.
  func title(stopName: String?) -> String {
    if let stopName, !stopName.isEmpty {
      return "\(kind.title) · \(stopName)"
    }
    // A number alone names nothing to the user (a shelter's "1"): with its kind.
    if name.isEmpty || name.allSatisfy(\.isNumber) {
      return name.isEmpty ? kind.title : "\(kind.title) \(name)"
    }
    return name
  }
}

/// A screen of tiles as the workout's summary cards: two by two (one a row with the large font), each its title
/// and sign in its color over a large value; holding a tile changes it.
private struct MetricTiles: View {
  let values: [MetricValue]
  let isLarge: Bool
  let onHold: (Int) -> Void

  var body: some View {
    let columns = isLarge ? 1 : 2
    let rows = stride(from: 0, to: values.count, by: columns).map { Array($0 ..< min($0 + columns, values.count)) }
    VStack(spacing: 6) {
      ForEach(rows, id: \.self) { row in
        HStack(spacing: 6) {
          ForEach(row, id: \.self) { index in
            tile(values[index])
              .onLongPressGesture { onHold(index) }
          }
          // A last tile alone keeps its width.
          if row.count < columns {
            Color.clear
          }
        }
      }
    }
  }

  private func tile(_ value: MetricValue) -> some View {
    VStack(alignment: .leading, spacing: 2) {
      // A long title first in a smaller size, as on Wear OS, then runs in its line as every label of the app.
      HStack(spacing: 4) {
        Image(systemName: value.image)
        MarqueeText(text: value.title, fitScale: 0.75)
      }
      .font(.system(size: isLarge ? 14 : 11, weight: .medium))
      .foregroundStyle(value.color)
      Spacer(minLength: 0)
      Text(value.text)
        .font(.system(size: isLarge ? 36 : 22, weight: .semibold, design: .rounded).monospacedDigit())
        .lineLimit(1)
        .minimumScaleFactor(0.5)
    }
    .padding(.horizontal, 8)
    .padding(.vertical, 6)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
    .background(Color.white.opacity(0.12), in: RoundedRectangle(cornerRadius: 14))
    .contentShape(RoundedRectangle(cornerRadius: 14))
  }
}

/// A chart on a screen of its own, in a card titled as the summary's.
private struct ChartCard<Content: View>: View {
  let title: String
  let image: String
  let color: Color
  @ViewBuilder let content: Content

  var body: some View {
    // A chart with its figures may be taller than the screen: it scrolls within its page.
    ScrollView {
      VStack(alignment: .leading, spacing: 4) {
        Label(title, systemImage: image)
          .font(.system(size: 13, weight: .medium))
          .foregroundStyle(color)
        content
      }
      .padding(8)
      .frame(maxWidth: .infinity, alignment: .topLeading)
      .background(Color.white.opacity(0.12), in: RoundedRectangle(cornerRadius: 14))
    }
  }
}

/// The metrics a field may show, as a list to pick from.
private struct MetricChoices: View {
  let choices: [WatchMetric]
  let onPick: (WatchMetric) -> Void

  var body: some View {
    List(choices, id: \.rawValue) { metric in
      Button {
        onPick(metric)
      } label: {
        MarqueeText(text: metric.title)
      }
    }
    .navigationTitle(L("watch_show_here"))
  }
}

extension WatchMetric {
  /// As the field is titled on the pages and in the choices.
  var title: String {
    switch self {
    case .elapsedTime: L("watch_elapsed_time")
    case .distance: L("placepage_distance")
    case .currentPace: L("watch_pace")
    case .averagePace: L("watch_average_pace")
    case .currentSpeed: L("watch_speed")
    case .averageSpeed: L("watch_average_speed")
    case .heartRate: L("watch_heart_rate")
    case .heartRateZone: L("watch_heart_rate_zone")
    case .ascent: L("elevation_profile_ascent")
    case .altitude: L("watch_elevation")
    case .energy: L("watch_active_energy")
    case .steps: L("watch_steps")
    case .remainingDistance: L("watch_distance_left")
    case .remainingTime: L("watch_time_left")
    case .arrival: L("watch_arrival")
    case .clockTime: L("watch_time_now")
    case .timeToSunset: L("watch_time_to_sunset")
    @unknown default: ""
    }
  }
}

/// The controls of the navigation, as the Workout app's, in the core's order, the same as on Wear OS
/// (wearable::screen::GetControls): Pause or Continue first and largest, used at every stop; then a lap by hand, Stop,
/// the way back to the start. Pause is there from the start, waiting on the approach to a route's start (no workout
/// counts yet), and the way back, which comes later, is last: nothing moves under the finger when they come (U5).
/// Under them, why the workout stands: the user's pause or the automatic one. The voice is in the settings only, as on
/// Wear OS (the user's choice).
struct NavigationControls: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @State private var isAskingWayBack = false

  private var controls: [WatchControl] {
    WatchLists.controls(countsLaps: navigator.startTime != nil && navigator.countsLaps,
                        canGoBackToStart: navigator.canGoBackToStart)
      .compactMap { WatchControl(rawValue: $0.intValue) }
  }

  var body: some View {
    VStack(spacing: 8) {
      if let activity = navigator.activity, controls.first == .pause {
        pauseButton(isWaiting: activity.waitsForRoute)
      }
      LazyVGrid(columns: [GridItem(.flexible(), alignment: .top), GridItem(.flexible(), alignment: .top)],
                spacing: 10) {
        ForEach(controls.filter { $0 != .pause }, id: \.self) { control in
          switch control {
          case .lap:
            self.control(L("watch_lap"), "flag.2.crossed.fill", .yellow) {
              navigator.markLap()
            }
          case .stop:
            StopNavigationButton { ask in
              self.control(L("navigation_stop_button"), "xmark", .red, action: ask)
            }
          // As the Compass app's Backtrack.
          case .backToStart:
            self.control(L("watch_back_to_start"), "arrow.uturn.backward", .green) {
              isAskingWayBack = true
            }
          default:
            EmptyView()
          }
        }
      }
      // Under the controls, which it would move under the finger when the automatic pause comes.
      if let pause = navigator.pause {
        // The first seconds of a lost signal read as on the bars, not as a pause (S7, review 9).
        let title = navigator.isPauseProvisional ? "watch_waiting_for_gps"
          : pause == .byUser ? "watch_paused" : "watch_auto_pause"
        Label(L(title), systemImage: "pause.fill")
          .font(.footnote.weight(.semibold))
          .foregroundStyle(.yellow)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
      }
    }
    .confirmationDialog(L("watch_back_to_start"), isPresented: $isAskingWayBack, titleVisibility: .visible) {
      Button(L("watch_back_same_way")) { goBack(sameWay: true) }
      Button(L("watch_back_by_route")) { goBack(sameWay: false) }
      Button(L("cancel"), role: .cancel) {}
    }
  }

  /// The pause by hand, or the way on from it; the full width, as large as a gloved finger wants it.
  private func pauseButton(isWaiting: Bool) -> some View {
    let isPaused = navigator.pause == .byUser
    let color: Color = isPaused ? .green : .yellow
    let title = L(isPaused ? "continue_button" : "watch_pause")
    return Button {
      navigator.setPausedByUser(!isPaused)
    } label: {
      Label(title, systemImage: isPaused ? "play.fill" : "pause.fill")
        .font(.headline)
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        .foregroundStyle(.black)
        .frame(maxWidth: .infinity, minHeight: 52)
        .background(color, in: Capsule())
    }
    .buttonStyle(.plain)
    .disabled(isWaiting)
    .opacity(isWaiting ? 0.4 : 1)
    .accessibilityLabel(title)
  }

  private func goBack(sameWay: Bool) {
    app.path.removeAll()
    navigator.backToStart(sameWay: sameWay)
  }

  private func control(_ title: String, _ image: String, _ color: Color,
                       action: @escaping () -> Void) -> some View {
    VStack(spacing: 4) {
      Button(action: action) {
        Image(systemName: image)
          .font(.title3.weight(.semibold))
          .foregroundStyle(color)
          .frame(width: 64, height: 44)
          .background(color.opacity(0.25), in: Capsule())
      }
      .buttonStyle(.plain)
      // The title under it, not the symbol's name ("Undo" for back to the start).
      .accessibilityLabel(title)
      Text(title)
        .font(.footnote)
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        .accessibilityHidden(true)
    }
  }
}

/// A lap ended: its number and moving time, for a few seconds. Dark, not of the laps' yellow: it also lies over the
/// controls, Pause yellow among them.
struct LapPanel: View {
  let lap: WatchLap

  var body: some View {
    let time = Duration.seconds(lap.seconds)
      .formatted(.time(pattern: lap.seconds >= 3600 ? .hourMinuteSecond : .minuteSecond))
    StatusPanel(text: "\(L("watch_lap")) \(lap.number) · \(time)", systemImage: "flag.2.crossed.fill",
                color: Color(argb: 0xFF20_2124), imageColor: .yellow)
  }
}

/// Stops the navigation after "Stop navigation?", unless that is turned off in the settings, as the Workout
/// app ends a workout; then its summary is shown on the map.
struct StopNavigationButton<Label: View>: View {
  @ViewBuilder let label: (_ ask: @escaping () -> Void) -> Label
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @AppStorage(Navigator.stopConfirmationKey) private var confirms = true
  @State private var isAsking = false

  var body: some View {
    label {
      if confirms, navigator.activity != nil {
        isAsking = true
      } else {
        stop()
      }
    }
    .confirmationDialog(L(isRecording ? "watch_stop_recording_question" : "watch_stop_navigation_question"),
                        isPresented: $isAsking, titleVisibility: .visible) {
      Button(L("navigation_stop_button"), role: .destructive, action: stop)
      Button(L("cancel"), role: .cancel) {}
    }
  }

  /// A recording: no route followed, nor a recovered one to follow once a position comes; also a navigation whose
  /// route could not be restored, as on Wear OS.
  private var isRecording: Bool {
    navigator.phase == .idle && navigator.activity != nil && !navigator.isWaitingToResume
  }

  private func stop() {
    app.path.removeAll()
    navigator.stop()
  }
}

extension Color {
  /// The panel of the next turn, as the phone's navigation.
  static let navigationPanel = Color(red: 0.12, green: 0.45, blue: 0.24)
}

extension Duration {
  /// Like "1 h 5 min" or "16 min".
  var formattedForRoute: String {
    formatted(.units(allowed: [.hours, .minutes], width: .narrow))
  }
}

extension Measurement where UnitType == UnitEnergy {
  static func energy(_ kilocalories: Double) -> String {
    Measurement<UnitEnergy>(value: kilocalories, unit: .kilocalories)
      .formatted(.measurement(width: .abbreviated, usage: .workout, numberFormatStyle: .number.precision(.fractionLength(0))))
  }
}

extension Measurement where UnitType == UnitSpeed {
  /// The unit of speed in the user's language and units: "км/ч", not the symbol "km/h" (U2).
  static var speedUnit: String {
    let formatter = MeasurementFormatter()
    formatter.unitStyle = .medium
    return formatter.string(from: MapModel.isImperial ? UnitSpeed.milesPerHour : UnitSpeed.kilometersPerHour)
  }

  /// In km/h or mph, as the user's units.
  static func speed(_ metersPerSecond: Double) -> String {
    Measurement<UnitSpeed>(value: metersPerSecond, unit: .metersPerSecond)
      .converted(to: MapModel.isImperial ? .milesPerHour : .kilometersPerHour)
      .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                              numberFormatStyle: .number.precision(.fractionLength(1))))
  }
}

extension Measurement where UnitType == UnitLength {
  /// A height in meters, in the user's units.
  static func altitude(_ meters: Int) -> String {
    let metric = !MapModel.isImperial
    return Measurement(value: Double(meters), unit: UnitLength.meters)
      .converted(to: metric ? .meters : .feet)
      .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                              numberFormatStyle: .number.precision(.fractionLength(0))))
  }
}

/// A trail tapped on the map, shown there as the phone's place page of a route, small to keep the map in
/// sight: its name, length and climbing (a tap opens its details); the other trails under the finger are
/// flipped through.
struct TrailPreviewCard: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    if let preview = app.trailPreview {
      let trail = preview.trail
      HStack(spacing: 2) {
        if preview.trails.count > 1 {
          flipButton("chevron.left", by: -1)
        }
        Button {
          app.path = [.trail(preview.index)]
        } label: {
          HStack(spacing: 6) {
            Image(systemName: trail.kind.systemImage)
              .foregroundStyle(Color(argb: trail.argb))
            VStack(alignment: .leading, spacing: 0) {
              MarqueeText(text: trail.name)
                .font(.footnote.weight(.semibold))
              if let elevation = app.previewElevation, let length = elevation.distances.last?.doubleValue {
                Text("\(WatchDistance(value: length, unit: .meters).formatted) · ↗ \(Measurement.altitude(elevation.ascent))")
                  .font(.caption2)
                  .foregroundStyle(.secondary)
              }
            }
            .lineLimit(1)
            .minimumScaleFactor(0.7)
            Spacer(minLength: 0)
          }
        }
        .buttonStyle(.plain)
        if preview.trails.count > 1 {
          flipButton("chevron.right", by: 1)
        }
      }
      .padding(.horizontal, 8)
      .padding(.vertical, 4)
      .background(.black.opacity(0.8), in: RoundedRectangle(cornerRadius: 12))
    }
  }

  private func flipButton(_ image: String, by step: Int) -> some View {
    Button {
      guard var preview = app.trailPreview else { return }
      preview.index = (preview.index + step + preview.trails.count) % preview.trails.count
      app.trailPreview = preview
    } label: {
      Image(systemName: image)
        .frame(width: 22, height: 30)
    }
    .buttonStyle(.plain)
  }
}

/// The way of a workout shown from its summary, as a tapped trail: its way of travel, name, length and
/// climbing; a tap opens the summary again.
struct WayPreviewCard: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    if let preview = app.wayPreview {
      let summary = preview.summary
      Button {
        app.path = [.navigation(summary.id)]
      } label: {
        HStack(spacing: 6) {
          Image(systemName: summary.type.workoutImage)
            .foregroundStyle(summary.type.color)
          VStack(alignment: .leading, spacing: 0) {
            MarqueeText(text: preview.name)
              .font(.footnote.weight(.semibold))
            let length = WatchDistance(value: summary.distanceMeters, unit: .meters).formatted
            Text(summary.ascentMeters.map { "\(length) · ↗ \(Measurement.altitude($0))" } ?? length)
              .font(.caption2)
              .foregroundStyle(.secondary)
          }
          .lineLimit(1)
          .minimumScaleFactor(0.7)
          Spacer(minLength: 0)
        }
      }
      .buttonStyle(.plain)
      .padding(.horizontal, 8)
      .padding(.vertical, 4)
      .background(.black.opacity(0.8), in: RoundedRectangle(cornerRadius: 12))
    }
  }
}

/// The bottom bar under the way of a workout: hide it, or go along it the same way of travel.
struct WayPreviewButtons: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    Button(role: .cancel, action: app.hideShownWay) {
      Image(systemName: "xmark")
    }
    Spacer()
    if let preview = app.wayPreview {
      Button(action: app.followShownWay) {
        Image(systemName: preview.followedType.systemImage)
      }
      .tint(.green)
      .mainAction(app.path.isEmpty)
    }
  }
}

/// The bottom bar under a trail tapped on the map: close it, or navigate along it from the tapped point.
struct TrailPreviewButtons: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    Button(role: .cancel) {
      app.trailPreview = nil
    } label: {
      Image(systemName: "xmark")
    }
    Spacer()
    if let trail = app.trailPreview?.trail {
      Button {
        app.follow(trail, type: trail.kind.routeType)
      } label: {
        Image(systemName: trail.kind.routeType == .bicycle ? "bicycle" : "figure.walk")
      }
      .tint(.green)
      .mainAction(app.path.isEmpty)
    }
  }
}

/// The bottom bar under the phone's route taken to the watch: hide it on the watch (while the phone navigates, it
/// asks whether to stop there too), what is left when the phone navigates, and its guidance on the watch, the way of
/// travel in green.
struct PhoneRouteButtons: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var phone: PhoneLink
  @State private var isAskingStop = false

  var body: some View {
    Button(role: .cancel) {
      if canStopOnPhone {
        isAskingStop = true
      } else {
        app.hidePhoneRoute()
      }
    } label: {
      Image(systemName: "xmark")
    }
    // The iPhone ended it meanwhile: nothing left to ask.
    .onChange(of: canStopOnPhone) { _, canStop in
      if !canStop {
        isAskingStop = false
      }
    }
    .confirmationDialog(L("watch_stop_navigation_question"), isPresented: $isAskingStop, titleVisibility: .visible) {
      Button(L("watch_hide_on_watch"), action: app.hidePhoneRoute)
      Button(L("watch_stop_on_iphone"), role: .destructive, action: app.stopPhoneNavigation)
      Button(L("cancel"), role: .cancel) {}
    }
    if let details = phone.details {
      RemainingView(details: details)
    } else {
      Spacer()
    }
    Button(action: app.followPhoneRoute) {
      Image(systemName: phone.routeState.watchType.systemImage)
    }
    .tint(.green)
    .accessibilityLabel(L("p2p_start"))
    .mainAction(app.path.isEmpty)
    // The iPhone that sent its route went quiet while it navigates (PhoneLink.isPhoneLost): the watch goes on by itself
    // along the same route, as a walk or a ride by its kind, or hides it. Asked once until the iPhone is back; when it
    // comes back unanswered, the question goes and nothing else moves.
    .alert(L("watch_iphone_not_connected"), isPresented: Binding(get: { phone.asksAboutLostPhone }, set: {
      if !$0 {
        phone.answerLostPhone()
      }
    })) {
      Button(L("watch_go_on_with_watch")) {
        phone.answerLostPhone()
        app.followPhoneRoute()
      }
      Button(L("watch_hide_on_watch"), role: .cancel) {
        phone.answerLostPhone()
        app.hidePhoneRoute()
      }
    }
    .onChange(of: phone.asksAboutLostPhone) { _, isAsking in
      if isAsking {
        WKInterfaceDevice.current().play(.notification)
      }
    }
  }

  /// The iPhone navigates and ends it on the watch's word; an older iPhone app does not.
  private var canStopOnPhone: Bool {
    phone.routeState.isNavigating && phone.routeState.navigationId != nil
  }
}

extension WatchRouteState {
  /// What the iPhone sent as the watch tells it apart: its id, 0 when nothing is sent. A sent navigation whose route
  /// is lost for a while (a failed reroute) keeps its id.
  var navigationKey: Int64 {
    navigationId ?? 0
  }

  /// The phone's way of travel as the watch's, as the core decides it for both watches (only on foot and by bicycle);
  /// nil for the others, which the watch ignores (PhoneLink).
  var routeType: WatchRouteType? {
    guard let routerType, let type = WatchRouter.phoneRouteType(ofRouter: routerType.coreRouter) else { return nil }
    return WatchRouteType(rawValue: type.intValue)
  }

  /// The way of travel of a route the watch took: on foot or by bicycle.
  var watchType: WatchRouteType {
    routeType ?? .pedestrian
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
      ForEach(parts) { part in
        HStack(spacing: 4) {
          Circle()
            .fill(part.color)
            .frame(width: 8, height: 8)
          // The numbers keep their place: a long name runs along its line.
          MarqueeText(text: part.name)
          Text((part.meters / total).formatted(.percent.precision(.fractionLength(0))))
            .monospacedDigit()
            .fixedSize()
          Text(WatchDistance(value: part.meters, unit: .meters).formatted)
            .foregroundStyle(.secondary)
            .monospacedDigit()
            .fixedSize()
            .frame(minWidth: 44, alignment: .trailing)
        }
        .font(.caption2)
      }
    }
  }
}
