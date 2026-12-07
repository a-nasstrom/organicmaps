import Charts
import CoreLocation
import SwiftUI

/// The next turn, as at the top of the phone's navigation screen: its direction, the distance to it, the
/// street after it and the turn after it when that one follows soon.
struct TurnPanel: View {
  let details: WatchNavigationDetails

  var body: some View {
    HStack(spacing: 8) {
      Image(systemName: details.turn.systemImage)
        .font(.system(size: 28, weight: .semibold))
        .overlay(alignment: .bottomTrailing) {
          if let exit = details.roundaboutExit {
            Text("\(exit)")
              .font(.system(size: 11, weight: .bold))
              .offset(x: 4, y: 4)
          }
        }
        .frame(minWidth: 32)
      VStack(alignment: .leading, spacing: 0) {
        if let distance = details.distanceToTurn {
          Text(distance.formatted)
            .font(.title3.weight(.semibold))
        }
        if let street = details.nextStreet {
          Text(street)
            .font(.footnote)
        }
      }
      .lineLimit(1)
      .minimumScaleFactor(0.7)
      Spacer(minLength: 0)
      if let then = details.thenTurn {
        VStack(spacing: 0) {
          Text(L("then_turn"))
            .font(.system(size: 10))
          Image(systemName: then.systemImage)
            .font(.footnote.weight(.semibold))
        }
        .opacity(0.85)
      }
    }
    .foregroundStyle(.white)
    .padding(.horizontal, 10)
    .padding(.vertical, 6)
    .background(Color.navigationPanel, in: RoundedRectangle(cornerRadius: 14))
  }
}

/// A state of the navigation instead of the next turn: off the route, recalculating.
struct StatusPanel: View {
  let text: String
  let systemImage: String?
  let color: Color

  var body: some View {
    HStack(spacing: 8) {
      if let systemImage {
        Image(systemName: systemImage)
      } else {
        ProgressView()
          .frame(width: 20, height: 20)
      }
      Text(text)
        .font(.headline)
        .lineLimit(2)
        .minimumScaleFactor(0.7)
      Spacer(minLength: 0)
    }
    .foregroundStyle(.white)
    .padding(.horizontal, 10)
    .padding(.vertical, 8)
    .background(color, in: RoundedRectangle(cornerRadius: 14))
  }
}

/// The route being planned, in the middle of the map, so that the wait is visible; cancel stops it.
struct PlanningPanel: View {
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    VStack(spacing: 8) {
      ProgressView()
      Text(L("watch_route_calculating"))
        .font(.headline)
        .multilineTextAlignment(.center)
      if let name = navigator.destination?.name, !name.isEmpty {
        Text(name)
          .font(.footnote)
          .foregroundStyle(.secondary)
          .lineLimit(2)
          .multilineTextAlignment(.center)
      }
      Button(L("cancel"), role: .cancel, action: navigator.cancel)
    }
    .padding(12)
    .background(.black.opacity(0.85), in: RoundedRectangle(cornerRadius: 16))
    .padding(.horizontal, 10)
  }
}

/// The end of a route, as outdoor apps sum a tour up: what was done.
struct ArrivalScreen: View {
  let arrival: Navigator.Arrival

  var body: some View {
    List {
      Section {
        VStack(alignment: .leading, spacing: 4) {
          Label(L("trip_finished"), systemImage: "flag.checkered")
            .font(.headline)
            .foregroundStyle(.green)
          if !arrival.name.isEmpty {
            Text(arrival.name)
              .font(.footnote)
          }
        }
      }
      Section {
        Label(WatchDistance(value: arrival.distanceMeters, unit: .meters).formatted, systemImage: "point.topleft.down.to.point.bottomright.curvepath")
        Label(Duration.seconds(arrival.duration).formattedForRoute, systemImage: "clock")
        if let ascent = arrival.ascentMeters {
          Label(Measurement.altitude(ascent), systemImage: "arrow.up.right")
        }
      }
    }
  }
}

/// What is left of the route, as at the bottom of the phone's navigation screen.
struct RemainingView: View {
  let details: WatchNavigationDetails

  var body: some View {
    VStack(spacing: 2) {
      HStack(spacing: 4) {
        if let seconds = details.remainingTimeSeconds {
          Text(Duration.seconds(seconds).formattedForRoute)
            .font(.headline)
          Text(Date.now.addingTimeInterval(TimeInterval(seconds)), style: .time)
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      HStack(spacing: 6) {
        if let distance = details.remainingDistance {
          Text(distance.formatted)
        }
        // The climbing left, as outdoor apps show it.
        if let ascent = details.remainingAscent, ascent > 0 {
          Text("↗ \(Measurement.altitude(ascent))")
        }
      }
      .font(.caption2)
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
          .frame(height: 3)
      }
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
    .padding(.horizontal, 10)
    .padding(.vertical, 4)
    .background(.black.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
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
        } else {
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
    Button(action: navigator.start) {
      Text(L("p2p_start"))
        .lineLimit(1)
        .minimumScaleFactor(0.6)
    }
    .fixedSize()
    .tint(.green)
  }
}

/// The route before the start, as the phone's route preview: time, length, arrival and heights.
struct RouteOverviewScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      Section {
        VStack(alignment: .leading, spacing: 2) {
          Text(Duration.seconds(navigator.timeSeconds).formattedForRoute)
            .font(.title3.weight(.semibold))
          HStack(spacing: 4) {
            Text(WatchDistance(value: navigator.distanceMeters, unit: .meters).formatted)
            Text("•")
            Text(Date.now.addingTimeInterval(navigator.timeSeconds), style: .time)
          }
          .font(.footnote)
          .foregroundStyle(.secondary)
        }
      }
      if let elevation = navigator.elevation {
        Section {
          ElevationView(elevation: elevation)
        }
      }
      Section {
        Button(L("p2p_start")) {
          app.path.removeAll()
          navigator.start()
        }
        .foregroundStyle(.green)
        // As the phone's reverse button for a trail.
        if navigator.canReverse {
          Button {
            navigator.reverse()
          } label: {
            Label(L("reverse_route"), systemImage: "arrow.up.arrow.down")
          }
        }
        Button(L("cancel"), role: .cancel) {
          app.path.removeAll()
          navigator.cancel()
        }
      }
    }
    .navigationTitle(navigator.destination?.name ?? "")
  }
}

/// The elevation chart with the ascent, descent and the lowest and highest points, as on the phone.
struct ElevationView: View {
  let elevation: WatchElevation

  private struct Point: Identifiable {
    var id: Int
    var distance: Double
    var altitude: Double
  }

  var body: some View {
    VStack(alignment: .leading, spacing: 6) {
      chart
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

  private var chart: some View {
    let points = zip(elevation.distances, elevation.altitudes).enumerated().map { index, pair in
      Point(id: index, distance: pair.0.doubleValue, altitude: pair.1.doubleValue)
    }
    // Some room above and below, and a flat track does not look steep.
    let padding = max(Double(elevation.maxAltitude - elevation.minAltitude) * 0.1, 10)
    let low = Double(elevation.minAltitude) - padding
    let high = Double(elevation.maxAltitude) + padding
    return Chart(points) { point in
      AreaMark(x: .value("distance", point.distance), yStart: .value("low", low),
               yEnd: .value("altitude", point.altitude))
        .foregroundStyle(.linearGradient(colors: [.green.opacity(0.6), .green.opacity(0.1)], startPoint: .top,
                                         endPoint: .bottom))
      LineMark(x: .value("distance", point.distance), y: .value("altitude", point.altitude))
        .foregroundStyle(.green)
        .lineStyle(StrokeStyle(lineWidth: 2))
    }
    .chartYScale(domain: low ... high)
    .chartXScale(domain: 0 ... max(points.last?.distance ?? 1, 1))
    .chartXAxis {
      AxisMarks(values: .automatic(desiredCount: 3)) { value in
        AxisGridLine()
        AxisValueLabel {
          if let meters = value.as(Double.self) {
            Text(WatchDistance(value: meters, unit: .meters).formatted)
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
    .frame(height: 90)
  }

  private func value(_ title: String, _ image: String, _ meters: Int) -> some View {
    VStack(alignment: .leading, spacing: 0) {
      Text(title)
        .font(.system(size: 11))
        .foregroundStyle(.secondary)
      Label(Measurement.altitude(meters), systemImage: image)
        .font(.footnote)
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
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

/// A place selected on the map, as the phone's place page: its name or coordinates, the distance to it, a
/// route there and sharing it.
struct PlaceScreen: View {
  let place: SelectedPlace
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel

  var body: some View {
    let title = place.name ?? String(format: "%.5f, %.5f", place.coordinate.latitude, place.coordinate.longitude)
    List {
      Section {
        VStack(alignment: .leading, spacing: 2) {
          Text(title)
            .font(.headline)
          if let location = model.myLocation {
            let meters = location.distance(from: CLLocation(latitude: place.coordinate.latitude,
                                                            longitude: place.coordinate.longitude))
            Text(WatchDistance(value: meters, unit: .meters).formatted)
              .font(.footnote)
              .foregroundStyle(.secondary)
          }
        }
      }
      Section(L("p2p_to_here")) {
        RouteTypeButtons { type in
          app.selection = nil
          app.route(to: title, latitude: place.coordinate.latitude, longitude: place.coordinate.longitude, type: type)
        }
        .listRowBackground(Color.clear)
      }
      if let url = URL(string: MWMWatchMap.shareURL(at: place.coordinate, zoom: model.zoom, name: place.name ?? "")) {
        let subject = place.name.map { String(format: L("share_place_subject"), $0) } ?? L("share_place_subject_default")
        ShareLink(item: url, subject: Text(subject), message: Text(subject)) {
          Label(L("share"), systemImage: "square.and.arrow.up")
        }
      }
    }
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
              Text(trail.name)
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
        Task { await app.follow(trail, type: trail.kind.routeType) }
      } label: {
        Image(systemName: trail.kind.routeType == .bicycle ? "bicycle" : "figure.walk")
      }
      .tint(.green)
    }
  }
}
