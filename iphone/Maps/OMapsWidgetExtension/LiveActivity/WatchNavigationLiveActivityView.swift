import SwiftUI
import WidgetKit

/// The next turn, how far it is, what is left and the arrival: the watch's side panel (SidePanel.swift) in one tile.
@available(iOS 18.0, *)
struct WatchNavigationLiveActivityView: View {
  @Environment(\.activityFamily) private var family
  let tile: WatchNavigationTile
  let isStale: Bool

  var body: some View {
    if family == .small {
      SmartStackTile(tile: tile, isStale: isStale)
    } else {
      LockScreenTile(tile: tile, isStale: isStale)
    }
  }
}

/// On the watch.
struct SmartStackTile: View {
  @Environment(\.isLuminanceReduced) private var isDimmed
  let tile: WatchNavigationTile
  let isStale: Bool

  var body: some View {
    GeometryReader { geometry in
      let height = geometry.size.height
      HStack(spacing: 0.12 * height) {
        TileSign(tile: tile, size: 0.52 * height)
        VStack(alignment: .leading, spacing: 0.03 * height) {
          TileDistance(tile: tile, isStale: isStale, size: 0.42 * height)
          TileRest(tile: tile, isStale: isStale, size: 0.22 * height)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
      }
      .padding(.horizontal, 0.14 * height)
      .frame(width: geometry.size.width, height: height)
    }
    .opacity(isDimmed ? 0.7 : 1)
    .activityBackgroundTint(.black)
  }
}

/// On the iPhone, in the style of the track recording's beside it.
private struct LockScreenTile: View {
  @Environment(\.isLuminanceReduced) private var isDimmed
  let tile: WatchNavigationTile
  let isStale: Bool

  var body: some View {
    TileRow(tile: tile, isStale: isStale)
      .padding(16)
      .opacity(isDimmed ? 0.7 : 1)
      .activityBackgroundTint(.black.opacity(0.2))
  }
}

/// On the lock screen and in the expanded Dynamic Island.
struct TileRow: View {
  let tile: WatchNavigationTile
  let isStale: Bool

  var body: some View {
    HStack(spacing: 14) {
      TileSign(tile: tile, size: 40)
      TileTurn(tile: tile, isStale: isStale, size: 28)
        .frame(maxWidth: .infinity, alignment: .leading)
      TileRest(tile: tile, isStale: isStale, size: 17, isColumn: true)
        .layoutPriority(1)
    }
  }
}

/// The turn's sign, as the watch draws it; never mirrored.
struct TileSign: View {
  let tile: WatchNavigationTile
  let size: CGFloat

  var body: some View {
    TurnGlyph(turn: tile.turn, roundaboutExit: tile.roundaboutExit, size: size)
      .foregroundStyle(Color.tileTurn)
      .environment(\.layoutDirection, .leftToRight)
      .accessibilityElement(children: .ignore)
      .accessibilityLabel(tile.turnName)
  }
}

/// The distance to the turn with the street's name under it.
struct TileTurn: View {
  let tile: WatchNavigationTile
  let isStale: Bool
  let size: CGFloat

  var body: some View {
    VStack(alignment: .leading, spacing: 2) {
      TileDistance(tile: tile, isStale: isStale, size: size)
      if let street = tile.street {
        Text(street)
          .font(.footnote)
          .foregroundStyle(.white.opacity(0.7))
          .lineLimit(1)
          // Never larger than the distance above it.
          .dynamicTypeSize(...DynamicTypeSize.xxLarge)
      }
    }
  }
}

struct TileDistance: View {
  let tile: WatchNavigationTile
  /// Nothing came for a while: a dash, never an old distance.
  let isStale: Bool
  let size: CGFloat

  var body: some View {
    (isStale ? WatchNavigationTile.Value(number: "–") : tile.distance).line(size: size, weight: .heavy)
      .foregroundStyle(.white)
      .contentTransition(.numericText())
  }
}

/// What is left and the arrival, in a line or under each other; without the room all of it gets smaller alike.
struct TileRest: View {
  private static let scales: [CGFloat] = [1, 0.92, 0.85, 0.78, 0.7]

  let tile: WatchNavigationTile
  let isStale: Bool
  let size: CGFloat
  var isColumn = false

  var body: some View {
    ViewThatFits(in: .horizontal) {
      ForEach(Self.scales, id: \.self) { rest(size: $0 * size) }
    }
    .opacity(isStale ? 0.5 : 1)
  }

  private func rest(size: CGFloat) -> some View {
    let layout = isColumn ? AnyLayout(VStackLayout(alignment: .trailing, spacing: 4))
      : AnyLayout(HStackLayout(spacing: 0.5 * size))
    return layout {
      tile.left?.line(size: size, weight: .bold)
        .foregroundStyle(.white)
      if let arrival = tile.arrival {
        HStack(spacing: 0.2 * size) {
          Image(systemName: "clock.fill")
            .font(.system(size: 0.75 * size, weight: .heavy))
            .accessibilityHidden(true)
          WatchNavigationTile.Value(number: arrival).line(size: size, weight: .bold)
        }
        .foregroundStyle(Color.tileArrival)
      }
    }
  }
}

private extension WatchNavigationTile.Value {
  /// The digits of the watch's panel; a long one gets smaller as a whole.
  func line(size: CGFloat, weight: Font.Weight) -> some View {
    let font = { (size: CGFloat) in Font.system(size: size, weight: weight, design: .rounded).monospacedDigit() }
    var text = AttributedString(number)
    text.font = font(size)
    if !unit.isEmpty {
      var end = AttributedString("\u{202F}\(unit)")
      end.font = font(0.65 * size)
      text += end
    }
    return Text(text).lineLimit(1).minimumScaleFactor(0.6)
  }
}

/// Of the watch's dark look: `m_turnArrow` and `m_accent` of libs/wearable/look.cpp.
private extension Color {
  static let tileTurn = Color(red: 0x2F / 255, green: 0x7C / 255, blue: 0xF6 / 255)
  static let tileArrival = Color(red: 1, green: 0x9F / 255, blue: 0x0A / 255)
}
