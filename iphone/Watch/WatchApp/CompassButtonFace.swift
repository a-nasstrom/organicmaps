import CoreText
import SwiftUI

/// What the position button of a turned map shows: the side of the world the top of the watch looks at, 0 the north,
/// then clockwise by 45°, and the turn of the needle's ends, degrees clockwise. Changed seldom: the button is drawn anew
/// with it.
struct CompassFace: Equatable {
  /// In the names of the strings.
  static let sides = ["n", "ne", "e", "se", "s", "sw", "w", "nw"]

  let side: Int
  let turn: Int

  /// The face for the north there on the screen, degrees clockwise from its top, after the shown one.
  init(north: Double, shown: CompassFace?) {
    side = WatchHeading.compassSide(north: north, shown: shown?.side ?? -1)
    turn = WatchHeading.compassTurn(north: north, shown: shown?.turn ?? -1)
  }

  /// The side's whole name, to be told.
  var name: String { L("watch_direction_\(Self.sides[side])") }
}

/// The position button of a turned map, as on Wear OS (CompassButtonFace.kt): the letters of the side the top of the
/// watch looks at, by the rim the needle's ends, red at the north and white at the south, each in two tones.
struct CompassButtonFace: View {
  private static let letters = CompassLetters(names: CompassFace.sides.map { L("watch_compass_\($0)") },
                                              height: MapCircleStyle.size)

  @Environment(\.palette) private var palette
  let face: CompassFace

  var body: some View {
    // The bar offers its button's height, another on each watch. The system's circle stays one only round something
    // narrow: the face is over it.
    GeometryReader { geometry in
      drawing(size: geometry.size.height)
        .position(x: geometry.size.width / 2, y: geometry.size.height / 2)
    }
    .frame(width: 1)
    .frame(idealHeight: MapCircleStyle.size)
    // Right to left the turn is mirrored: the east would be on the left.
    .environment(\.layoutDirection, .leftToRight)
  }

  private func drawing(size: CGFloat) -> some View {
    ZStack {
      NeedleEnd(left: Color(red: 0.94, green: 0.34, blue: 0.29), right: Color(red: 0.79, green: 0.22, blue: 0.17))
        .rotationEffect(.degrees(Double(face.turn)))
      NeedleEnd(left: Color(white: 0.78), right: Color(white: 0.96))
        .rotationEffect(.degrees(Double(face.turn) + 180))
      Self.letters.paths[face.side]
        .applying(CGAffineTransform(translationX: size / 2, y: size / 2)
          .scaledBy(x: size / MapCircleStyle.size, y: size / MapCircleStyle.size))
        .fill(palette.primaryText)
    }
    .frame(width: size, height: size)
  }
}

/// Under the face on a light map: the system's glass is light there, and the letters are white. Of the circle's own size,
/// or a lighter ring is left around it.
struct CompassDisc: View {
  private static let opacity = 0.35

  @Environment(\.palette) private var palette

  var body: some View {
    Circle()
      .fill(palette.panel.opacity(Self.opacity))
      .aspectRatio(1, contentMode: .fill)
  }
}

/// An end of the needle at the top of the button: its left half in one tone, the right one in the other.
private struct NeedleEnd: View {
  let left: Color
  let right: Color

  var body: some View {
    ZStack {
      Half(side: -1).fill(left)
      Half(side: 1).fill(right)
    }
  }

  /// Sizes in shares of the button's height, as on Wear OS.
  private struct Half: Shape {
    let side: CGFloat

    func path(in rect: CGRect) -> Path {
      let tip = rect.minY + 0.04 * rect.height
      let base = tip + 0.13 * rect.height
      var path = Path()
      path.move(to: CGPoint(x: rect.midX, y: tip))
      path.addLine(to: CGPoint(x: rect.midX + side * 0.07 * rect.height, y: base))
      path.addLine(to: CGPoint(x: rect.midX, y: base))
      path.closeSubpath()
      return path
    }
  }
}

/// The outlines of the eight sides' letters around their middles in a button of that height: of one size for one letter
/// and of a smaller one for two, both smaller in a language whose widest would come to the needle's ends.
struct CompassLetters {
  /// How far from the middle the letters may come: a point short of the ends, wherever they are.
  private static let reach = 0.3

  let paths: [Path]

  init(names: [String], height: CGFloat) {
    let outlines = names.map { Self.outline($0, size: height * ($0.count > 1 ? 0.27 : 0.38)) }
    paths = zip(names, outlines).map { name, outline in
      let alike = zip(names, outlines).filter { ($0.0.count > 1) == (name.count > 1) }.map { Self.radius($0.1) }
      let scale = min(1, height * Self.reach / (alike.max() ?? 1))
      return outline.applying(CGAffineTransform(scaleX: scale, y: scale))
    }
  }

  private static func outline(_ name: String, size: CGFloat) -> Path {
    let font = UIFont.systemFont(ofSize: size, weight: .bold)
    let line = CTLineCreateWithAttributedString(NSAttributedString(string: name, attributes: [.font: font]))
    let outline = CGMutablePath()
    for run in CTLineGetGlyphRuns(line) as? [CTRun] ?? [] {
      let count = CTRunGetGlyphCount(run)
      var glyphs = [CGGlyph](repeating: 0, count: count)
      var places = [CGPoint](repeating: .zero, count: count)
      CTRunGetGlyphs(run, CFRange(), &glyphs)
      CTRunGetPositions(run, CFRange(), &places)
      // The font that has the letters, another than asked for in some languages.
      let attributes = CTRunGetAttributes(run) as NSDictionary
      let own = attributes[kCTFontAttributeName].map { $0 as! CTFont } ?? font as CTFont
      for (glyph, place) in zip(glyphs, places) {
        if let path = CTFontCreatePathForGlyph(own, glyph, nil) {
          outline.addPath(path, transform: CGAffineTransform(translationX: place.x, y: place.y))
        }
      }
    }
    // The glyphs' y goes up.
    let bounds = outline.boundingBoxOfPath
    return Path(outline).applying(CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: -bounds.midX, ty: bounds.midY))
  }

  /// From the button's middle to the farthest corner of the letters.
  private static func radius(_ outline: Path) -> CGFloat {
    let bounds = outline.cgPath.boundingBoxOfPath
    return hypot(bounds.width / 2, bounds.height / 2)
  }
}
