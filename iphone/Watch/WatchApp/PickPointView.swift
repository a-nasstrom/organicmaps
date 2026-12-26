import SwiftUI

/// Choosing a point of the map: the mark stands in the middle, the map moves under it (wearable/pick_point.hpp).
/// Observed apart from the map: what is under the mark changes as it moves.
@MainActor
final class PointPick: ObservableObject {
  /// Under the mark; nil until the map answers first.
  @Published var picked: WatchPicked?
}

/// The mark: the core's parts one over another, as Wear OS draws them.
struct PickMarkView: View {
  private static let side: CGFloat = 40

  @EnvironmentObject private var model: MapModel
  @ObservedObject var pick: PointPick

  var body: some View {
    let hasTarget = pick.picked.map { $0.kind != .point } ?? false
    MarkPartsView(parts: WatchPickMarkPart.parts(in: model.view, hasTarget: hasTarget), side: Self.side)
      .allowsHitTesting(false)
      .accessibilityHidden(true)
  }
}

/// A mark of the core's parts, its point at the middle of the frame.
struct MarkPartsView: View {
  let parts: [WatchPickMarkPart]
  let side: CGFloat

  var body: some View {
    Canvas { context, size in
      context.translateBy(x: size.width / 2, y: size.height / 2)
      for part in parts {
        let path = Path(part.path), color = GraphicsContext.Shading.color(Color(argb: part.argb))
        if part.width > 0 {
          context.stroke(path, with: color, lineWidth: part.width)
        } else {
          context.fill(path, with: color)
        }
      }
    }
    .frame(width: side, height: side)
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
          let detail = pick.picked?.detail ?? " "
          Marquee(fitScale: 0.7) { Text(detail).monospacedDigit() }
            .font(.caption2)
            .foregroundStyle(palette.secondaryText)
            // Without the position the coordinates.
            .told(app.map.myLocation == nil ? detail : Spoken.named("placepage_distance", detail))
        }
        Spacer(minLength: 0)
        if !isBesidePanel {
          Image(systemName: "chevron.forward")
            .font(.footnote.weight(.semibold))
            .foregroundStyle(palette.secondaryText)
            .accessibilityHidden(true)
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
    .accessibilityHint(L("details"))
    // Double Tap opens it too.
    .mainAction()
  }
}
