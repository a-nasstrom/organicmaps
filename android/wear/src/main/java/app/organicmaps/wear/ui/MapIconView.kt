package app.organicmaps.wear.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import app.organicmaps.wear.map.MapIcon
import app.organicmaps.wear.map.View
import kotlin.math.roundToInt

/** The view shown, given by [WearApp]. */
internal val LocalMapView = staticCompositionLocalOf<View> { error("No view is given") }

/** Of an icon in a row of a list. */
internal val LIST_ICON = 24.dp

/**
 * The map's icon of a place, as on the map in the view shown; [isOutline]: its rim and glyph alone, for the dimmed
 * screen. Its row or screen says the place's name.
 */
@Composable
internal fun MapIconView(icon: MapIcon, size: Dp, isOutline: Boolean = false) {
    val colors = icon.colors(LocalMapView.current)
    val glyphs = remember { MapIcon.glyphs.asImageBitmap() }
    Canvas(Modifier.size(size)) {
        val rim = colors.rimWidth * this.size.width
        val radius = (this.size.width - rim) / 2
        if (!isOutline) drawCircle(colors.surface, radius)
        drawGlyph(glyphs, icon, MapIcon.glyphSize, if (isOutline) colors.onBlack else colors.glyph)
        drawCircle(if (isOutline) colors.onBlack else colors.rim, radius, style = Stroke(rim))
    }
}

/** Its glyph alone, on a surface that tells the kind itself. */
@Composable
internal fun MapGlyphView(icon: MapIcon, size: Dp, color: Color) {
    val glyphs = remember { MapIcon.glyphs.asImageBitmap() }
    Canvas(Modifier.size(size)) { drawGlyph(glyphs, icon, share = 1f, color) }
}

private fun DrawScope.drawGlyph(glyphs: ImageBitmap, icon: MapIcon, share: Float, color: Color) {
    val side = (size.width * share).roundToInt()
    val origin = ((size.width - side) / 2).roundToInt()
    drawImage(
        glyphs,
        srcOffset = IntOffset(icon.glyph.left, icon.glyph.top),
        srcSize = IntSize(icon.glyph.width(), icon.glyph.height()),
        dstOffset = IntOffset(origin, origin),
        dstSize = IntSize(side, side),
        colorFilter = ColorFilter.tint(color),
    )
}
