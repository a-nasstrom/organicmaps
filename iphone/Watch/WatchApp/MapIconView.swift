import SwiftUI

/// The map's icon of a place, as on the map in the view shown. Its row says the place's name.
struct MapIconView: View {
  @Environment(\.palette) private var palette
  let icon: WatchMapIcon
  let size: CGFloat

  var body: some View {
    let colors = icon.colors(in: palette.view)
    Circle()
      .fill(Color(argb: colors.surface))
      .overlay { MapGlyphView(icon: icon, size: size * WatchMapIcon.glyphSize, color: Color(argb: colors.glyph)) }
      .overlay { Circle().strokeBorder(Color(argb: colors.rim), lineWidth: size * colors.rimWidth) }
      .frame(width: size, height: size)
      .accessibilityHidden(true)
  }
}

/// Its glyph alone, on a surface that tells the kind itself.
struct MapGlyphView: View {
  let icon: WatchMapIcon
  let size: CGFloat
  let color: Color

  var body: some View {
    Image(decorative: icon.glyph, scale: 1)
      .renderingMode(.template)
      .resizable()
      .interpolation(.high)
      .foregroundStyle(color)
      .frame(width: size, height: size)
      // A sign of the map: not mirrored right to left.
      .environment(\.layoutDirection, .leftToRight)
  }
}
