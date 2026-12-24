import simd
import SwiftUI

/// The labels over the map's frame, a layer of their own: the frame is moved, turned and scaled to the camera, a label
/// only goes to its place there, upright and in its size, but a text along a line turns with the line. The user's marks
/// are among them. On an outing the name of the way being followed is under the position.
struct MapLabelsView: View {
  @EnvironmentObject private var model: MapModel
  @ObservedObject var layer: MapLayer

  var body: some View {
    // The screen's size, not that of the bigger frame: the views beside it are placed by the screen's points.
    Color.clear
      .overlay {
        if let frame = layer.frame {
          let place = MapLabelsCanvas.Place(layer.placement, sizePx: frame.sizePx)
          MapLabelsCanvas(labels: frame.labels, sizePx: place.isWhole ? frame.screenPx : frame.sizePx,
                          scale: model.scale, place: place, capsules: wholeCapsules(of: frame, at: place))
            .equatable()
            .offset(place.isWhole ? .zero : layer.placement.offset)
        }
      }
      .overlay {
        // Over the map's labels, under the name of the way: the line does not cut it.
        ScaleRingView(ring: model.scaleRing)
        if let position = layer.position, let wayName = layer.frame?.labels.wayName {
          Image(decorative: wayName.image, scale: model.scale)
            .position(x: position.point.x + wayName.centerPx.x / model.scale,
                      y: position.point.y + wayName.centerPx.y / model.scale)
        }
      }
      .allowsHitTesting(false)
      .accessibilityHidden(true)
  }

  /// The names of places seen whole where the camera shows them now, by their numbers.
  private func wholeCapsules(of frame: MapLayer.Frame, at place: MapLabelsCanvas.Place) -> [Int] {
    let offset = layer.placement.offset
    // The frame is centered on the screen, then moved.
    let origin = place.isWhole ? .zero
      : CGPoint(x: (frame.screenPx.width - frame.sizePx.width) / 2 + offset.width * model.scale,
                y: (frame.screenPx.height - frame.sizePx.height) / 2 + offset.height * model.scale)
    return frame.labels.capsules.indices.filter { index in
      let capsule = frame.labels.capsules[index]
      let center = place.matrix.project(capsule.centerPx), size = capsule.sizePx
      return model.isNameWhole(CGRect(x: origin.x + center.x - size.width / 2, y: origin.y + center.y - size.height / 2,
                                      width: size.width, height: size.height))
    }
  }
}

/// Drawn again only for other labels or when the frame is turned or scaled: moved, it goes as it is. Tilted, each label
/// moves by its own way: it is drawn again for every step.
private struct MapLabelsCanvas: View, Equatable {
  /// Where the frame's pixels go, as MapLayer.Placement.
  struct Place: Equatable {
    let degrees: Double
    let matrix: simd_double3x3
    /// To the screen's pixels, the frame's move too; within the frame otherwise.
    let isWhole: Bool

    init(_ placement: MapLayer.Placement, sizePx: CGSize) {
      degrees = placement.rotation
      isWhole = placement.projection != nil
      let center = CGPoint(x: placement.anchor.x * sizePx.width, y: placement.anchor.y * sizePx.height)
      matrix = placement.projection ?? simd_double3x3(
        CGAffineTransform(translationX: center.x, y: center.y)
          .rotated(by: placement.rotation * .pi / 180)
          .scaledBy(x: placement.scale, y: placement.scale)
          .translatedBy(x: -center.x, y: -center.y)
      )
    }
  }

  let labels: WatchMapLabels
  let sizePx: CGSize
  let scale: CGFloat
  let place: Place
  /// The numbers of the capsules shown.
  let capsules: [Int]

  nonisolated static func == (lhs: Self, rhs: Self) -> Bool {
    lhs.labels === rhs.labels && lhs.sizePx == rhs.sizePx && lhs.scale == rhs.scale && lhs.place == rhs.place &&
      lhs.capsules == rhs.capsules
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
      for index in capsules {
        draw(labels.capsules[index], in: context)
      }
    }
    .frame(width: sizePx.width / scale, height: sizePx.height / scale)
  }

  private func draw(_ label: WatchMapLabel, in context: GraphicsContext) {
    let center = place.matrix.project(label.centerPx), size = label.sizePx
    let image = Image(decorative: label.image, scale: 1)
    guard label.angle != 0 else {
      // On whole pixels a text is sharp.
      let origin = CGPoint(x: (center.x - size.width / 2).rounded(), y: (center.y - size.height / 2).rounded())
      context.draw(image, in: CGRect(origin: origin, size: size))
      return
    }
    var context = context
    context.translateBy(x: center.x, y: center.y)
    context.rotate(by: .radians(label.angle) + .degrees(place.degrees))
    context.draw(image, in: CGRect(x: -size.width / 2, y: -size.height / 2, width: size.width, height: size.height))
  }

  private func draw(_ badge: WatchMapBadge, in context: GraphicsContext) {
    let center = place.matrix.project(badge.centerPx)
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
