import SwiftUI
import WatchKit

/// The panel's small form (wearable::screen::MinimalPanel): a round mark at the left over the map with one number, or
/// the next turn as it comes near. The way done fills its rim; with something wrong all of it takes the state's color.
/// It opens the same cards as the panel.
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
  private static let diameter: CGFloat = 48
  private static let rim: CGFloat = 3

  private static var scale: CGFloat { WKInterfaceDevice.current().screenBounds.width / baseScreenWidth }
  private var scale: CGFloat { Self.scale }

  /// On the screen, in points: at the left, a little under the middle, where no notice reaches; `isRaised`: a card lies
  /// there, the mark is beside the clock, clear of the roundest corner.
  static func frame(isRaised: Bool) -> CGRect {
    let size = diameter * scale
    let low = 0.6 * WKInterfaceDevice.current().screenBounds.height - size / 2
    return CGRect(x: 4 * scale, y: isRaised ? 12 * scale : low, width: size, height: size)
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
    if panel.state == .wrongWay {
      TurnGlyph(turn: .uTurnLeft, size: 25 * scale)
        .foregroundStyle(color ?? palette.turnArrow)
    } else if let turn = panel.turn {
      VStack(spacing: 1 * scale) {
        HStack(spacing: 1 * scale) {
          TurnGlyph(turn: details?.turn ?? .none, roundaboutExit: details?.roundaboutExit,
                    size: (turn.isDistanceShown ? 20 : 27) * scale)
            .foregroundStyle(color ?? palette.turnArrow)
          if let pause {
            OutingStateSign(state: pause, size: 10 * scale)
          }
        }
        if turn.isDistanceShown {
          PanelValue(distance: turn.meters)
            .line(font: digits(12), unitFont: digits(10))
            .foregroundStyle(color ?? palette.primaryText)
        }
      }
    } else {
      let value = PanelValue(panel.mainField)
      VStack(spacing: -1 * scale) {
        if let pause {
          OutingStateSign(state: pause, size: 12 * scale)
        }
        Text(value.number)
          .font(digits(value.number.count < 3 ? 22 : 19))
          .foregroundStyle(color ?? palette.primaryText)
        if pause == nil {
          Text(value.unit)
            .font(.system(size: 9 * scale, weight: .semibold, design: .rounded))
            .foregroundStyle(color ?? palette.secondaryText)
        }
      }
    }
  }

  /// The user's pause or the automatic one, told apart by the usual panel's signs: over the number, which is a speed
  /// then, in place of its unit, or beside the turn.
  private var pause: WatchOutingState? {
    switch panel.state {
    case .paused: .paused
    case .autoPaused: .autoPaused
    default: nil
    }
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
    let value = panel.turn.map { PanelValue(distance: $0.meters) } ?? PanelValue(panel.mainField)
    let title = panel.turn == nil ? panel.mainField.metric.title
      : details?.turn.words(roundaboutExit: details?.roundaboutExit)
    return [state, title, "\(value.number) \(value.unit)"].compactMap(\.self).joined(separator: ", ")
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
