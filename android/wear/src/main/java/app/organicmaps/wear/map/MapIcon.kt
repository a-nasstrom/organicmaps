package app.organicmaps.wear.map

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Rect
import androidx.compose.ui.graphics.Color
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.AheadKind

/**
 * An icon of the map outside of it, in a list or a notice (wearable/list_icons.hpp): what the place is for, by the
 * core's number, and its white glyph.
 */
internal data class MapIcon(val group: Int, val glyph: Rect) {
    /** In a view: of the circle, its rim and its glyph; [onBlack] of the rim and the glyph alone. */
    data class Colors(val surface: Color, val rim: Color, val glyph: Color, val onBlack: Color, val rimWidth: Float)

    fun colors(view: View): Colors = colors.getOrPut(view to group) {
        val argb = WearMapNative.nativeIconColors(view.ordinal, group).map(::Color)
        Colors(argb[0], argb[1], argb[2], argb[3], WearMapNative.nativeIconRimWidth(view.ordinal).toFloat())
    }

    /** For the system's surfaces, which color it themselves. */
    fun glyphBitmap(): Bitmap = Bitmap.createBitmap(glyphs, glyph.left, glyph.top, glyph.width(), glyph.height())

    companion object {
        private val colors = HashMap<Pair<View, Int>, Colors>()

        /** Of all the icons; read with the core ready. */
        val glyphs: Bitmap by lazy {
            val png = WearMapNative.nativeListGlyphsPng()
            BitmapFactory.decodeByteArray(png, 0, png.size)
        }

        /** Of the circle's size. */
        val glyphSize by lazy { WearMapNative.nativeIconGlyphSize().toFloat() }

        private val ahead by lazy { AheadKind.entries.map { read(WearMapNative.nativeAheadIcon(it.ordinal)) } }

        /** None for the user's marks, the stops and the finish. */
        fun of(kind: AheadKind): MapIcon? = ahead[kind.ordinal]

        /** Of a category of the search. */
        fun of(categoryKey: String): MapIcon? = read(WearMapNative.nativeCategoryIcon(categoryKey))

        private fun read(icon: IntArray): MapIcon? =
            if (icon.isEmpty()) null else MapIcon(icon[0], Rect(icon[1], icon[2], icon[3], icon[4]))
    }
}
