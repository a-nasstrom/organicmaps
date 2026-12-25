package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.RectF
import android.graphics.Typeface
import androidx.compose.ui.graphics.toArgb
import app.organicmaps.wear.core.WearMapNative

/**
 * The point whose direction the map shows, and how far it is; no [distance] while the position is not known. Its [name]
 * may be empty.
 */
internal data class MapDirection(val lat: Double, val lon: Double, val name: String, val distance: String)

/**
 * The direction to a point ("Direction to a point" in docs/WEARABLES_FEATURES.md): its mark on the map, or one at the
 * edge of what is seen of it, pointing there, with the distance. Their places are the core's
 * (wearable/point_direction.hpp), worked out as the map is drawn: it asks for no frames of its own.
 */
internal class DirectionPainter(private val density: Float, private val requestDisplay: () -> Unit) {
    @Volatile
    var shown: MapDirection? = null
        private set
    private val mark = MarkPartsPainter(density, WearMapNative::nativeDirectionMark)
    private val text = HaloText(FONT_DP * density, Typeface.create(Typeface.DEFAULT, FONT_WEIGHT, false))

    // Of the frame being drawn. Set on the render thread.
    @Volatile
    private var placed: Pair<MapDirection, DirectionMarks>? = null

    /** Of the distance in the frame being drawn, null without one: the other texts keep off it. Render thread. */
    var textFrame: RectF? = null
        private set

    /** Of the marks and the distance in the frame being drawn. Render thread. */
    val frames: List<RectF>
        get() {
            val reach = MARK_REACH_DP * density
            val marks = placed?.second?.let { listOfNotNull(it.target, it.edge) }.orEmpty()
            return marks.map { (x, y) -> RectF(x - reach, y - reach, x + reach, y + reach) } + listOfNotNull(textFrame)
        }

    /** As drawn last; null for none. From any thread. */
    val marks: DirectionMarks? get() = placed?.second

    /** Null for none. From any thread. */
    fun show(direction: MapDirection?) {
        shown = direction
        requestDisplay()
    }

    /** For the frame to be drawn, before what keeps off the distance; it keeps off [wayName]. Render thread. */
    fun prepare(scene: MapScene, size: MapSize, map: Long, wayName: RectF?) {
        val direction = shown
        if (direction == null) {
            placed = null
            textFrame = null
            return
        }
        text.setLarge(size.isLargeFont)
        val width = text.width(direction.distance)
        val name = wayName?.run { floatArrayOf(left, top, right, bottom) } ?: floatArrayOf()
        val marks = place(direction, scene, size, map, floatArrayOf(width, text.height) + name)
        placed = direction to marks
        textFrame =
            marks.text?.let { (x, y) ->
                RectF(x - width / 2, y - text.height / 2, x + width / 2, y + text.height / 2)
            }
    }

    /** Over the map, its labels and the ring of scale, under the position. Render thread. */
    fun draw(canvas: Canvas, view: View) {
        val (direction, marks) = placed ?: return
        marks.target?.let { mark.draw(canvas, view, kind = false, it) }
        marks.edge?.let { mark.draw(canvas, view, kind = true, it, marks.angle) }
        marks.text?.let { (x, y) ->
            val palette = Palette.of(view)
            text.setColors(palette.primaryText.toArgb(), palette.panel.toArgb())
            text.draw(canvas, direction.distance, x, y)
        }
    }

    private fun place(
        direction: MapDirection,
        scene: MapScene,
        size: MapSize,
        map: Long,
        texts: FloatArray,
    ): DirectionMarks {
        val camera = scene.camera
        // From the arrow as drawn, which glides to the position the distance is from.
        val position = scene.position?.takeIf { direction.distance.isNotEmpty() }
        val target = doubleArrayOf(direction.lat, direction.lon)
        val clock = floatArrayOf(0f, 0f, size.widthPx.toFloat(), CLOCK_HEIGHT_DP * density)
        val screen =
            floatArrayOf(
                size.widthPx.toFloat(),
                size.heightPx.toFloat(),
                if (scene.isRoundScreen) 1f else 0f,
                density,
            )
        return DirectionMarks.read(
            WearMapNative.nativeDirectionMarks(
                map,
                camera.lat,
                camera.lon,
                camera.zoom,
                size.widthPx,
                size.heightPx,
                camera.heading,
                camera.centerOffsetXPx,
                camera.centerOffsetYPx,
                camera.tilt.degrees,
                if (position == null) target else target + doubleArrayOf(position.lat, position.lon),
                scene.controls + clock,
                screen,
                panelWidth = 1.0 - scene.freeWidthPx / size.widthPx,
                texts,
            ),
        )
    }

    private companion object {
        // PointDirection.font on watchOS.
        const val FONT_DP = 14f
        const val FONT_WEIGHT = 600

        // kDirectionMarkReach in wearable/point_direction.cpp.
        const val MARK_REACH_DP = 10f
    }
}
