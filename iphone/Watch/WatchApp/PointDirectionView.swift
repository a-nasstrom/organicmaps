import CoreLocation
import SwiftUI

/// The direction to a chosen point (wearable/point_direction.hpp): its mark on the map, or one at the edge of what is
/// seen of it, pointing there, with the distance. Observed apart from the map, as it follows each move of the camera.
@MainActor
final class PointDirection: ObservableObject {
  struct Drawing: Equatable {
    /// The middles, points of the screen.
    var target: CGPoint?
    var edge: CGPoint?
    /// Of the edge mark, degrees clockwise from the screen's top.
    var angle = 0.0
    var text: String
    var textCenter: CGPoint?
    var textSize: CGSize
  }

  static let font = UIFont.systemFont(ofSize: 14, weight: .semibold)
  private static let key = "WatchPointDirection"

  @Published private(set) var drawing: Drawing?

  /// Kept through a restart of the app, as a recording is.
  private let core = WatchPointDirection(saved: UserDefaults.standard.string(forKey: PointDirection.key))
  private var text = ""
  private var textSize = CGSize.zero

  /// A route is planned: its marks alone are on the map, the direction is back if it is not started.
  var isHidden = false {
    didSet {
      if isHidden {
        drawing = nil
      }
    }
  }

  var isSet: Bool {
    CLLocationCoordinate2DIsValid(core.target)
  }

  /// On the map, to be tapped or picked there: its name may be empty.
  var shown: WatchMapBookmark? {
    isSet && !isHidden ? WatchMapBookmark(coordinate: core.target, argb: 0, name: core.name) : nil
  }

  /// Of the marks and the distance, points of the screen.
  var frames: [CGRect] {
    guard let drawing else { return [] }
    // kDirectionMarkReach in wearable/point_direction.cpp.
    let reach: CGFloat = 10
    let marks = [drawing.target, drawing.edge].compactMap { $0 }
      .map { CGRect(origin: $0, size: .zero).insetBy(dx: -reach, dy: -reach) }
    return marks + [textFrame].compactMap { $0 }
  }

  var textFrame: CGRect? {
    guard let drawing, let center = drawing.textCenter else { return nil }
    let size = drawing.textSize
    return CGRect(x: center.x - size.width / 2, y: center.y - size.height / 2, width: size.width, height: size.height)
  }

  /// Not only pointed to from the map's edge.
  var isTargetSeen: Bool {
    drawing?.target != nil
  }

  /// Points of the screen, on the target's mark or on the one at the edge.
  func isTapped(at point: CGPoint, radius: CGFloat) -> Bool {
    guard let drawing else { return false }
    var marks = WatchDirectionMarks()
    if let target = drawing.target {
      marks.target = target
      marks.hasTarget = true
    }
    if let edge = drawing.edge {
      marks.edge = edge
      marks.hasEdge = true
    }
    return MWMWatchMap.isTap(point, on: marks, radius: radius)
  }

  func set(_ target: CLLocationCoordinate2D, name: String) {
    core.set(target, name: name)
    save()
  }

  func clear() {
    core.clear()
    drawing = nil
    save()
  }

  /// Whether the point is reached, true once for a target.
  func isReached(at position: CLLocationCoordinate2D) -> Bool {
    guard core.onPosition(position) else { return false }
    save()
    return true
  }

  func distance(from position: CLLocationCoordinate2D) -> String {
    core.distance(from: position)
  }

  private func save() {
    UserDefaults.standard.set(core.saved, forKey: Self.key)
  }

  /// For the camera. The marks go with the `shown` position, which glides to the last one, `position`; the distance is
  /// from that. `controls` lie over the map; the distance keeps off `wayName`, points of the screen.
  func update(shown: CLLocationCoordinate2D?, position: CLLocationCoordinate2D?, map: MWMWatchMap, camera: MapCamera,
              sizePx: CGSize, panelWidth: Double, controls: [NSNumber], wayName: CGRect?, scale: CGFloat) {
    guard isSet, !isHidden else { return }
    let distance = position.map(distance(from:)) ?? ""
    if distance != text {
      text = distance
      textSize = NSAttributedString(string: text, attributes: [.font: Self.font]).size()
    }
    let marks = map.directionMarks(to: core.target, position: shown ?? kCLLocationCoordinate2DInvalid,
                                   textSizePx: CGSize(width: textSize.width * scale, height: textSize.height * scale),
                                   wayName: wayName?.applying(CGAffineTransform(scaleX: scale, y: scale)) ?? .null,
                                   controls: controls, pxPerPoint: scale, panelWidth: panelWidth, center: camera.center,
                                   zoom: camera.zoom, heading: camera.heading, centerOffsetPx: camera.centerOffsetPx,
                                   tilt: camera.tilt, sizePx: sizePx)
    let toPoints = CGAffineTransform(scaleX: 1 / scale, y: 1 / scale)
    let next = Drawing(target: marks.hasTarget ? marks.target.applying(toPoints) : nil,
                       edge: marks.hasEdge ? marks.edge.applying(toPoints) : nil, angle: marks.angle, text: text,
                       textCenter: marks.hasText ? marks.text.applying(toPoints) : nil, textSize: textSize)
    if next != drawing {
      drawing = next
    }
  }
}

/// Under the position, over the map and its labels.
struct PointDirectionView: View {
  @EnvironmentObject private var model: MapModel
  @ObservedObject var direction: PointDirection

  var body: some View {
    if let drawing = direction.drawing {
      ZStack {
        if let target = drawing.target {
          MarkPartsView(parts: WatchPickMarkPart.directionTarget(in: model.view), side: 24)
            .position(target)
        }
        if let edge = drawing.edge {
          MarkPartsView(parts: WatchPickMarkPart.directionEdge(in: model.view), side: 24)
            .rotationEffect(.degrees(drawing.angle))
            .position(edge)
        }
        if let center = drawing.textCenter {
          HaloText(text: drawing.text, font: PointDirection.font)
            .position(center)
        }
      }
      .allowsHitTesting(false)
      // One element: the halo's copies of the text are not read.
      .accessibilityElement(children: .ignore)
      .accessibilityLabel(L("watch_direction"))
      .accessibilityValue(drawing.text)
    }
  }
}
