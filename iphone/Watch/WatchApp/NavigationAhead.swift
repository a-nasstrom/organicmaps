import CoreLocation
import SwiftUI

extension NavigationStatsScreen {
  /// What lies ahead: the places, the stops and the finish with the way to each. One screen without scrolling on any
  /// watch: as many of the next water, toilets and two sights as fit, the title opening them all.
  var aheadPage: some View {
    GeometryReader { geometry in
      VStack(alignment: .leading, spacing: AheadRow.spacing) {
        Button { app.path.append(.ahead) } label: {
          HStack(spacing: 4) {
            Text(L("watch_ahead"))
            Image(systemName: "chevron.forward")
          }
          .font(.system(size: 14, weight: .semibold))
          .foregroundStyle(palette.good)
          .frame(maxWidth: .infinity, minHeight: AheadRow.titleHeight, alignment: .leading)
        }
        .buttonStyle(.touchTarget(top: 7, bottom: AheadRow.spacing / 2))
        let fitting = Int((geometry.size.height - AheadRow.titleHeight) / (AheadRow.height + AheadRow.spacing))
        ForEach(navigator.aheadHighlights(count: max(fitting, 1)), id: \.routeMeters) { point in
          AheadRow(point: point, way: navigator.way(to: point), stopName: navigator.stopName(of: point))
        }
      }
    }
    .tag(Self.aheadPage)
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
    .screenTitle(L("watch_ahead"))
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

/// A place ahead as a tile: its icon of the map or its sign, its name or kind, and the way to it: distance, time
/// and climbing.
private struct AheadRow: View {
  @Environment(\.palette) private var palette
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
    .buttonStyle(.touchTarget(top: Self.spacing / 2, bottom: Self.spacing / 2))
  }

  private var row: some View {
    HStack(spacing: 6) {
      if let icon = WatchMapIcon.of(point.kind) {
        MapIconView(icon: icon, size: 20)
      } else {
        Image(systemName: point.kind.image)
          .font(.system(size: 14, weight: .semibold))
          .foregroundStyle(point.kind.color)
          .frame(width: 20)
      }
      VStack(alignment: .leading, spacing: 0) {
        MarqueeText(text: point.title(stopName: stopName))
          .font(.system(size: 14, weight: .semibold))
        if let way {
          let distance = WatchDistance(value: max(way.meters, 0), unit: .meters).formatted
          let left = "\(distance)  \(Duration.seconds(way.seconds).formattedForRoute)"
          // The climb gives way to the time on a narrow watch.
          ViewThatFits(in: .horizontal) {
            if way.ascent >= 1 {
              let whole = "\(left)  ↗ \(Measurement.altitude(Int(way.ascent.rounded())))"
              Text(whole)
                .accessibilityLabel(whole.signsInWords)
            }
            Text(left)
              .accessibilityLabel(left.signsInWords)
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
    .background(palette.cardSurface, in: RoundedRectangle(cornerRadius: 10))
  }
}

extension WatchAheadKind {
  /// Of what is not a place of the map: those have its icons (WatchMapIcon).
  var image: String {
    switch self {
    case .stop: "mappin.circle.fill"
    case .finish: "flag.checkered"
    default: "mappin"
    }
  }

  /// Of its notice, and of the sign of what is not a place of the map.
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
      return "\(kind.title) • \(stopName)"
    }
    // A number alone names nothing to the user (a shelter's "1"): with its kind.
    if name.isEmpty || name.allSatisfy(\.isNumber) {
      return name.isEmpty ? kind.title : "\(kind.title) \(name)"
    }
    return name
  }
}
