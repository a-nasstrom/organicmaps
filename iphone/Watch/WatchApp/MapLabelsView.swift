import SwiftUI

/// The labels over the map's frame, a layer of their own: the frame is moved, turned and scaled to the camera, a label
/// only goes to its place there, upright and in its size, but a text along a line turns with the line. On an outing the
/// name of the way being followed is under the position.
struct MapLabelsView: View {
  @EnvironmentObject private var model: MapModel
  @ObservedObject var layer: MapLayer

  var body: some View {
    // The screen's size, not that of the bigger frame: the views beside it are placed by the screen's points.
    Color.clear
      .overlay {
        if let frame = layer.frame {
          MapLabelsCanvas(labels: frame.labels, sizePx: frame.sizePx, scale: model.scale,
                          turn: MapLabelsCanvas.Turn(layer.placement))
            .equatable()
            .offset(layer.placement.offset)
        }
      }
      .overlay {
        if let position = layer.position, let wayName = layer.frame?.labels.wayName {
          Image(decorative: wayName.image, scale: model.scale)
            .position(x: position.point.x + wayName.centerPx.x / model.scale,
                      y: position.point.y + wayName.centerPx.y / model.scale)
        }
      }
      .allowsHitTesting(false)
      .accessibilityHidden(true)
  }
}

/// Drawn again only for other labels or when the frame is turned or scaled: moved, it goes as it is.
private struct MapLabelsCanvas: View, Equatable {
  /// How the frame is turned and scaled around its anchor, as MapLayer.Placement.
  struct Turn: Equatable {
    let degrees: Double
    let scale: Double
    let anchor: UnitPoint

    init(_ placement: MapLayer.Placement) {
      degrees = placement.rotation
      scale = placement.scale
      anchor = placement.anchor
    }

    func place(_ pointPx: CGPoint, sizePx: CGSize) -> CGPoint {
      let center = CGPoint(x: anchor.x * sizePx.width, y: anchor.y * sizePx.height)
      let transform = CGAffineTransform(translationX: center.x, y: center.y)
        .rotated(by: degrees * .pi / 180)
        .scaledBy(x: scale, y: scale)
        .translatedBy(x: -center.x, y: -center.y)
      return pointPx.applying(transform)
    }
  }

  let labels: WatchMapLabels
  let sizePx: CGSize
  let scale: CGFloat
  let turn: Turn

  nonisolated static func == (lhs: Self, rhs: Self) -> Bool {
    lhs.labels === rhs.labels && lhs.sizePx == rhs.sizePx && lhs.scale == rhs.scale && lhs.turn == rhs.turn
  }

  var body: some View {
    Canvas { context, _ in
      // In the frame's pixels.
      context.scaleBy(x: 1 / scale, y: 1 / scale)
      for label in labels.labels {
        draw(label, in: context)
      }
      for badge in labels.badges {
        draw(badge, in: context)
      }
      for capsule in labels.capsules {
        draw(capsule, in: context)
      }
    }
    .frame(width: sizePx.width / scale, height: sizePx.height / scale)
  }

  private func draw(_ label: WatchMapLabel, in context: GraphicsContext) {
    let center = turn.place(label.centerPx, sizePx: sizePx), size = label.sizePx
    let image = Image(decorative: label.image, scale: 1)
    guard label.angle != 0 else {
      // On whole pixels a text is sharp.
      let origin = CGPoint(x: (center.x - size.width / 2).rounded(), y: (center.y - size.height / 2).rounded())
      context.draw(image, in: CGRect(origin: origin, size: size))
      return
    }
    var context = context
    context.translateBy(x: center.x, y: center.y)
    context.rotate(by: .radians(label.angle) + .degrees(turn.degrees))
    context.draw(image, in: CGRect(x: -size.width / 2, y: -size.height / 2, width: size.width, height: size.height))
  }

  private func draw(_ badge: WatchMapBadge, in context: GraphicsContext) {
    let center = turn.place(badge.centerPx, sizePx: sizePx)
    let circle = CGRect(origin: center, size: .zero).insetBy(dx: -badge.radiusPx, dy: -badge.radiusPx)
    context.fill(Path(ellipseIn: circle), with: .color(Color(argb: badge.fillArgb)))
    if badge.isDot {
      let inner = CGRect(origin: center, size: .zero).insetBy(dx: -badge.symbolSizePx / 2, dy: -badge.symbolSizePx / 2)
      context.fill(Path(ellipseIn: inner), with: .color(Color(argb: badge.symbolArgb)))
      return
    }
    var symbol = context.resolve(Image(systemName: badge.symbol.image))
    symbol.shading = .color(Color(argb: badge.symbolArgb))
    // Within its square, in its own proportions.
    let fit = badge.symbolSizePx / max(symbol.size.width, symbol.size.height)
    let size = CGSize(width: symbol.size.width * fit, height: symbol.size.height * fit)
    context.draw(symbol, in: CGRect(x: center.x - size.width / 2, y: center.y - size.height / 2,
                                    width: size.width, height: size.height))
  }
}
