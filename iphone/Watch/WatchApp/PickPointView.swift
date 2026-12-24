import SwiftUI

/// Choosing a point of the map: the mark stands in the middle, the map moves under it (wearable/pick_point.hpp).
/// Observed apart from the map: what is under the mark changes as it moves.
@MainActor
final class PointPick: ObservableObject {
  /// The mark's look, chosen in the debug builds' settings until the owner's choice.
  static let lookKey = "WatchPickMark"

  /// Under the mark; nil until the map answers first.
  @Published var picked: WatchPicked?
  /// The map moves under the mark, by the finger, the crown or a slide.
  @Published var isMoving = false
}

/// The mark, the point it tells at the middle of its frame.
struct PickMarkView: View {
  @EnvironmentObject private var model: MapModel
  @ObservedObject var pick: PointPick
  @AppStorage(PointPick.lookKey) private var look = WatchPickMarkLook.ring.rawValue

  var body: some View {
    PickMark(look: WatchPickMarkLook(rawValue: look) ?? .ring, view: model.view, lift: pick.isMoving ? 1 : 0,
             hasTarget: pick.picked.map { $0.kind != .point } ?? false)
      .animation(.easeOut(duration: WatchPickMarkPart.liftSeconds), value: pick.isMoving)
      .allowsHitTesting(false)
      .accessibilityHidden(true)
  }
}

/// The core's parts one over another, as Wear OS draws them.
private struct PickMark: View, Animatable {
  /// Room for the raised pin.
  private static let side: CGFloat = 96

  let look: WatchPickMarkLook
  let view: WatchView
  var lift: Double
  let hasTarget: Bool

  var animatableData: Double {
    get { lift }
    set { lift = newValue }
  }

  var body: some View {
    Canvas { context, size in
      context.translateBy(x: size.width / 2, y: size.height / 2)
      for part in WatchPickMarkPart.parts(of: look, view: view, lift: lift, hasTarget: hasTarget) {
        let path = Path(part.path), color = GraphicsContext.Shading.color(Color(argb: part.argb))
        if part.width > 0 {
          context.stroke(path, with: color, style: StrokeStyle(lineWidth: part.width, lineCap: .round, lineJoin: .round))
        } else {
          context.fill(path, with: color)
        }
      }
    }
    .frame(width: Self.side, height: Self.side)
  }
}

/// What is under the mark and how far: a tap opens its card, with the route there and the rest.
struct PickPlate: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @ObservedObject var pick: PointPick
  /// Half as wide.
  let isBesidePanel: Bool

  var body: some View {
    Button(action: app.takePicked) {
      HStack(spacing: 6) {
        VStack(alignment: .leading, spacing: 0) {
          MarqueeText(text: AppModel.title(of: pick.picked), fitScale: isBesidePanel ? 0.65 : 1)
            .font(.footnote.weight(.semibold))
          // Its line is kept until the first answer.
          Marquee(fitScale: 0.7) { Text(pick.picked?.detail ?? " ").monospacedDigit() }
            .font(.caption2)
            .foregroundStyle(palette.secondaryText)
        }
        Spacer(minLength: 0)
        if !isBesidePanel {
          Image(systemName: "chevron.forward")
            .font(.footnote.weight(.semibold))
            .foregroundStyle(palette.secondaryText)
        }
      }
      .foregroundStyle(palette.primaryText)
      .padding(.horizontal, isBesidePanel ? 8 : 10)
      .padding(.vertical, 5)
      .frame(minHeight: 40)
      .background(palette.panel.opacity(0.8), in: RoundedRectangle(cornerRadius: 12))
      .contentShape(RoundedRectangle(cornerRadius: 12))
    }
    .buttonStyle(.plain)
    .disabled(pick.picked == nil)
    // Double Tap opens it too.
    .mainAction()
  }
}
