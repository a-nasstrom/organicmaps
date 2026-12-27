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
