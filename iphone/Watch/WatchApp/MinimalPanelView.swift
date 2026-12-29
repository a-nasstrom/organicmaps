import SwiftUI
import WatchKit

/// The panel's small form (wearable::screen::MinimalPanel): a round mark at the top left over the map with one number,
/// or the next turn as it comes near. The way done fills its rim; with something wrong all of it takes the state's
/// color, and the state's sign is there for those who do not see it. It opens the same cards as the panel.
struct MinimalPanelView: View {
  @Environment(\.palette) private var palette
  let panel: WatchMinimalPanel
  /// The turn's sign.
  let details: WatchNavigationDetails?
  let isDarkMap: Bool
  let hasCards: Bool
  let isMain: Bool
  let onOpen: () -> Void

  /// The sizes are of the smallest screen (SE 40 mm), all larger alike with the others.
  private static let baseScreenWidth: CGFloat = 162
  private static let diameter: CGFloat = 44
  private static let rim: CGFloat = 3

  private static var scale: CGFloat { WKInterfaceDevice.current().screenBounds.width / baseScreenWidth }
  private var scale: CGFloat { Self.scale }

  /// On the screen, in points: in the menu button's place, beside the clock, clear of the roundest corner.
  static var frame: CGRect {
    CGRect(x: 6 * scale, y: 12 * scale, width: diameter * scale, height: diameter * scale)
  }

  var body: some View {
    let color = palette.minimalPanel(panel.state)
    Button(action: onOpen) {
      content(color)
        .lineLimit(1)
        .minimumScaleFactor(0.6)
        .padding(.horizontal, (Self.rim + 2) * scale)
        .frame(width: Self.diameter * scale, height: Self.diameter * scale)
        // Darker over the light map: the red of off the route has to be read on it.
        .background(palette.panel.opacity(isDarkMap ? 0.65 : 0.8), in: Circle())
        .overlay { rim(color) }
        .contentShape(Circle())
    }
    .opensCards(hasCards: hasCards, isMain: isMain, onOpen: onOpen)
    .accessibilityLabel(label)
  }

  @ViewBuilder private func content(_ color: Color?) -> some View {
    if panel.isSignAlone {
      sign(25)
        .foregroundStyle(color ?? palette.turnArrow)
    } else if let meters = panel.metersToRoute?.doubleValue {
      signOver(distance: meters, color) {
        sign(16)
          .frame(height: 19 * scale)
      }
    } else if let turn = panel.turn {
      signOver(distance: turn.isDistanceShown ? turn.meters : nil, color, lift: isAlone ? 2 : 1) {
        HStack(spacing: 1 * scale) {
          TurnGlyph(turn: details?.turn ?? .none, roundaboutExit: details?.roundaboutExit,
                    size: turnSize(turn) * scale)
            .foregroundStyle(color ?? palette.turnArrow)
          sign(10)
        }
      }
    } else {
      let value = PanelValue(panel.mainField)
      VStack(spacing: (isAlone ? -1 : 1) * scale) {
        sign(10)
        Text(value.number)
          .font(digits(isAlone ? (value.number.count < 3 ? 22 : 19) : 13.5))
          // The chord inside the rim there, narrower under a sign: a wide one gets smaller.
          .frame(maxWidth: (isAlone ? 32 : 27) * scale)
          .foregroundStyle(color ?? palette.primaryText)
        if isAlone {
          Text(value.unit)
            .font(.system(size: 9 * scale, weight: .semibold, design: .rounded))
            // As the distance under the turn: a longer one gets smaller, the number stays where it is.
            .frame(maxWidth: 26 * scale, minHeight: UIFont.systemFont(ofSize: 9 * scale).lineHeight)
            .foregroundStyle(color ?? palette.secondaryText)
        }
      }
    }
  }

  /// Without a state's sign.
  private var isAlone: Bool { panel.state == .usual }

  /// Smaller with the state's sign beside it: together they are as wide as the circle.
  private func turnSize(_ turn: WatchPanelTurn) -> CGFloat {
    turn.isDistanceShown ? (isAlone ? 19 : 17) : (isAlone ? 27 : 22)
  }

  private func signOver(distance: Double?, _ color: Color?, lift: CGFloat = 2,
                        @ViewBuilder sign: () -> some View) -> some View {
    VStack(spacing: -1 * scale) {
      sign()
      if let distance {
        PanelValue(distance: distance)
          .line(font: digits(10.5), unitFont: digits(9), minScale: 0.5)
          // The chord inside the rim there; a longer one gets smaller.
          .frame(maxWidth: 27 * scale)
          .foregroundStyle(color ?? palette.primaryText)
      }
    }
    // The distance a little higher, where the circle is wider.
    .offset(y: distance == nil ? 0 : -lift * scale)
  }

  /// The state's, as on the usual panel and the dimmed screen; nothing in the usual state.
  @ViewBuilder private func sign(_ size: CGFloat) -> some View {
    switch panel.state {
    case .wrongWay: TurnGlyph(turn: .uTurnLeft, size: size * scale)
    case .rerouting: symbol("arrow.triangle.2.circlepath", size)
    case .offRoute: symbol("exclamationmark.triangle.fill", size)
    case .positionLost: OutingStateSign(state: .positionLost, size: size * scale)
    case .paused: OutingStateSign(state: .paused, size: size * scale)
    case .autoPaused: OutingStateSign(state: .autoPaused, size: size * scale)
    default: EmptyView()
    }
  }

  private func symbol(_ name: String, _ size: CGFloat) -> some View {
    Image(systemName: name)
      .font(.system(size: size * scale, weight: .bold))
      .foregroundStyle(palette.minimalPanel(panel.state) ?? palette.primaryText)
  }

  /// From the top clockwise; without a route a thin edge alone.
  @ViewBuilder private func rim(_ color: Color?) -> some View {
    if let progress = panel.progress?.doubleValue {
      let width = Self.rim * scale
      Circle()
        .inset(by: width / 2)
        .stroke(color?.opacity(0.4) ?? palette.panelEdge, lineWidth: width)
      Circle()
        .inset(by: width / 2)
        .trim(from: 0, to: progress)
        .rotation(.degrees(-90))
        .stroke(color ?? palette.progressDone, style: StrokeStyle(lineWidth: width, lineCap: .round))
    } else {
      Circle()
        .inset(by: 0.75)
        .stroke(color ?? palette.panelEdge, lineWidth: 1.5)
    }
  }

  private func digits(_ size: CGFloat) -> Font {
    .system(size: size * scale, weight: .heavy, design: .rounded).monospacedDigit()
  }

  private var label: String {
    let state: String? = switch panel.state {
    case .rerouting: L("watch_rerouting")
    case .positionLost: L("watch_waiting_for_gps")
    case .wrongWay: L("watch_turn_around")
    case .offRoute: L("watch_off_route")
    case .paused: L("watch_paused")
    case .autoPaused: L("watch_auto_pause")
    default: nil
    }
    let wayBack = panel.metersToRoute.map { PanelValue(distance: $0.doubleValue) }.map { "\($0.number) \($0.unit)" }
    let value = panel.turn.map { PanelValue(distance: $0.meters) } ?? PanelValue(panel.mainField)
    let title = panel.turn == nil ? panel.mainField.metric.title
      : details?.turn.words(roundaboutExit: details?.roundaboutExit)
    return [state, wayBack, title, "\(value.number) \(value.unit)"].compactMap(\.self).joined(separator: ", ")
  }
}

extension WatchPanelForm {
  static let key = "WatchPanelForm"
}

@MainActor
extension AppModel {
  /// The panel's small form, while the panel is there.
  var minimalPanel: WatchMinimalPanel? {
    sidePanelInput.map { WatchMinimalPanel($0, isRerouting: navigator.isRerouting) }
  }
}
