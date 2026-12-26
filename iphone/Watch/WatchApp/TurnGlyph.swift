import SwiftUI

/// A turn's arrow as one thick line with round ends, in the current color: the system's arrows are thinner and their
/// ends square. The finish is a flag of the same line, a roundabout a ring with room for the exit's number. VoiceOver
/// is told the turn by what holds it (WatchTurn.words).
struct TurnGlyph: View {
  let turn: WatchTurn
  var roundaboutExit: Int?
  /// The height and the width, the line's ends within.
  let size: CGFloat

  var body: some View {
    let line = TurnLine.widthShare * size
    TurnLine(turn: turn)
      .stroke(style: StrokeStyle(lineWidth: line, lineCap: .round, lineJoin: .round))
      .padding(line / 2)
      .overlay {
        if turn.isOnRoundabout, let roundaboutExit {
          Text("\(roundaboutExit)")
            .font(.system(size: 0.4 * size, weight: .heavy, design: .rounded))
            .position(x: TurnLine.ring.x * (size - line) + line / 2, y: TurnLine.ring.y * (size - line) + line / 2)
        }
      }
      .frame(width: size, height: size)
  }
}

extension WatchTurn {
  private static let locale = VoiceGuide.voiceLocale()

  /// The turn in the voice's words, as on Wear OS: "Turn left."
  func words(roundaboutExit: Int?) -> String {
    WatchRouter.text(turn: rawValue, roundaboutExit: roundaboutExit ?? 0, locale: Self.locale)
  }
}

private extension WatchTurn {
  var isOnRoundabout: Bool { self == .enterRoundabout || self == .stayOnRoundabout }
}

/// In a unit square, y down.
private struct TurnLine: Shape {
  static let widthShare: CGFloat = 0.16
  static let ring = CGPoint(x: 0.5, y: 0.37)
  private static let ringRadius: CGFloat = 0.37
  private static let head: CGFloat = 0.36
  private static let corner: CGFloat = 0.1

  let turn: WatchTurn

  func path(in rect: CGRect) -> Path {
    let toUnit = CGAffineTransform(translationX: rect.minX, y: rect.minY).scaledBy(x: rect.width, y: rect.height)
    // The turns to the right are those to the left in a mirror.
    let mirror = CGAffineTransform(translationX: 1, y: 0).scaledBy(x: -1, y: 1)
    switch turn {
    case .none, .straight, .startAtEndOfStreet:
      return Self.arrow([(0.5, 1), (0.5, 0)]).applying(toUnit)
    case .left: return Self.arrow(Self.left).applying(toUnit)
    case .right: return Self.arrow(Self.left).applying(mirror.concatenating(toUnit))
    case .slightLeft, .exitHighwayLeft: return Self.arrow(Self.slightLeft).applying(toUnit)
    case .slightRight, .exitHighwayRight: return Self.arrow(Self.slightLeft).applying(mirror.concatenating(toUnit))
    case .sharpLeft: return Self.arrow(Self.sharpLeft).applying(toUnit)
    case .sharpRight: return Self.arrow(Self.sharpLeft).applying(mirror.concatenating(toUnit))
    case .uTurnLeft: return Self.uTurnLeft.applying(toUnit)
    case .uTurnRight: return Self.uTurnLeft.applying(mirror.concatenating(toUnit))
    case .enterRoundabout, .stayOnRoundabout: return Self.roundabout.applying(toUnit)
    case .leaveRoundabout: return Self.roundaboutExit.applying(toUnit)
    case .destination: return Self.flag.applying(toUnit)
    }
  }

  private static let left: [(CGFloat, CGFloat)] = [(0.8, 1), (0.8, 0.36), (0.06, 0.36)]
  private static let slightLeft: [(CGFloat, CGFloat)] = [(0.76, 1), (0.76, 0.54), (0.2, 0)]
  private static let sharpLeft: [(CGFloat, CGFloat)] = [(0.8, 1), (0.8, 0.1), (0.14, 0.76)]

  /// The line through the points, its corners a little round, and the head at its end.
  private static func arrow(_ points: [(CGFloat, CGFloat)]) -> Path {
    let points = points.map { CGPoint(x: $0.0, y: $0.1) }
    var path = Path()
    path.move(to: points[0])
    for index in 1 ..< points.count - 1 {
      path.addArc(tangent1End: points[index], tangent2End: points[index + 1], radius: corner)
    }
    let tip = points[points.count - 1]
    path.addLine(to: tip)
    addHead(to: &path, tip: tip, from: points[points.count - 2])
    return path
  }

  /// Two arms back from the tip, at 45° to the line that comes from `from`.
  private static func addHead(to path: inout Path, tip: CGPoint, from: CGPoint) {
    let back = atan2(from.y - tip.y, from.x - tip.x)
    let arms = [back - .pi / 4, back + .pi / 4].map {
      CGPoint(x: tip.x + head * cos($0), y: tip.y + head * sin($0))
    }
    path.move(to: arms[0])
    path.addLine(to: tip)
    path.addLine(to: arms[1])
  }

  private static var uTurnLeft: Path {
    var path = Path()
    path.move(to: CGPoint(x: 0.86, y: 1))
    path.addLine(to: CGPoint(x: 0.86, y: 0.3))
    path.addArc(center: CGPoint(x: 0.56, y: 0.3), radius: 0.3, startAngle: .zero, endAngle: .degrees(180),
                clockwise: true)
    let tip = CGPoint(x: 0.26, y: 0.84)
    path.addLine(to: tip)
    addHead(to: &path, tip: tip, from: CGPoint(x: 0.26, y: 0.3))
    return path
  }

  private static var roundabout: Path {
    var path = circle(ring, ringRadius)
    path.move(to: CGPoint(x: ring.x, y: ring.y + ringRadius))
    path.addLine(to: CGPoint(x: ring.x, y: 1))
    return path
  }

  /// The way in and out in one line: to which side it leaves is not known here.
  private static var roundaboutExit: Path {
    let center = CGPoint(x: 0.5, y: 0.66)
    let radius: CGFloat = 0.2
    var path = circle(center, radius)
    path.move(to: CGPoint(x: 0.5, y: 1))
    path.addLine(to: CGPoint(x: 0.5, y: center.y + radius))
    let onRing = CGPoint(x: 0.5, y: center.y - radius)
    let tip = CGPoint(x: 0.5, y: 0)
    path.move(to: onRing)
    path.addLine(to: tip)
    addHead(to: &path, tip: tip, from: onRing)
    return path
  }

  private static func circle(_ center: CGPoint, _ radius: CGFloat) -> Path {
    Path(ellipseIn: CGRect(x: center.x - radius, y: center.y - radius, width: 2 * radius, height: 2 * radius))
  }

  private static var flag: Path {
    var path = Path()
    path.move(to: CGPoint(x: 0.14, y: 1))
    path.addLine(to: CGPoint(x: 0.14, y: 0.02))
    path.addLine(to: CGPoint(x: 0.94, y: 0.02))
    path.addLine(to: CGPoint(x: 0.72, y: 0.3))
    path.addLine(to: CGPoint(x: 0.94, y: 0.58))
    path.addLine(to: CGPoint(x: 0.14, y: 0.58))
    return path
  }
}
