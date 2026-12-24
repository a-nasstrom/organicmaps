package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.os.Handler
import android.os.SystemClock
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toArgb
import app.organicmaps.wear.core.WearMapNative
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.min
import kotlin.math.sin

/**
 * The ring of scale around the map's center while the user zooms ("Ring of scale" in docs/WEARABLES_FEATURES.md): it
 * lies on the map, its radius a round distance written on it. Render thread only. While the ring holds it asks for no
 * frames, while it fades for each, and for none once it is gone.
 */
internal class ScaleRingPainter(
    private val density: Float,
    private val handler: Handler,
    private val requestDisplay: () -> Unit,
) {
    // Created with the first zoom: the core is loaded by then.
    private val fader by lazy { WearMapNative.nativeRingFaderCreate() }
    private var zoomedAt = 0L
    private var lastStep = 0L
    private val tick = Runnable { tick() }

    /** Of the text along the ring, by the angle clockwise from the right. */
    private class Place(val angle: Double, val isBeside: Boolean)

    // The shown ring's meters, 0 for none, as nativeScaleRing takes and gives them.
    private val meters = DoubleArray(1)
    private var place = PLACES.first()

    private var lineColor = Color.Black
    private var edgeColor = Color.White
    private val line = stroke(LINE_DP * density)
    private val edge = stroke(EDGE_DP * density)
    private val text = Paint(TEXT_FLAGS).apply { textAlign = Paint.Align.CENTER }
    private val halo = stroke(0f).apply { textAlign = Paint.Align.CENTER }
    private val metrics = Paint.FontMetrics()
    private val ring = Path()
    private val label = RectF()

    /** Before the first draw, and as the view changes. */
    fun setColors(palette: Palette) {
        lineColor = palette.primaryText
        edgeColor = palette.panel
    }

    /** The uptime of the last zoom by hand, 0 where no ring is shown: it is gone at once. */
    fun update(newZoomedAt: Long) {
        if (newZoomedAt != zoomedAt) {
            zoomedAt = newZoomedAt
            lastStep = SystemClock.uptimeMillis()
            if (newZoomedAt != 0L) {
                WearMapNative.nativeRingFaderAim(fader)
            } else {
                WearMapNative.nativeRingFaderStep(fader, Double.POSITIVE_INFINITY)
            }
        }
        if (zoomedAt == 0L) return
        step()
        handler.removeCallbacks(tick)
        if (!WearMapNative.nativeRingFaderIsSettled(fader)) handler.postDelayed(tick, delay())
    }

    // Whole, the ring needs no new frame: only its time goes on.
    private fun tick() {
        step()
        if (WearMapNative.nativeRingFaderGet(fader) < 1) requestDisplay() else handler.postDelayed(tick, delay())
    }

    private fun delay() = if (WearMapNative.nativeRingFaderGet(fader) < 1) 0 else HOLD_TICK_MS

    private fun step() {
        val now = SystemClock.uptimeMillis()
        WearMapNative.nativeRingFaderStep(fader, (now - lastStep) / MS_PER_S)
        lastStep = now
    }

    /**
     * Around the camera's center: the followed position, else the screen's middle. The text goes below and to the
     * right, or to the next place along the ring where it [fits] on the screen.
     */
    fun draw(canvas: Canvas, scene: MapScene, size: MapSize, largeFont: Boolean, fits: (RectF) -> Boolean) {
        val alpha = if (zoomedAt == 0L) 0.0 else WearMapNative.nativeRingFaderGet(fader)
        if (alpha == 0.0) {
            meters[0] = 0.0
            place = PLACES.first()
            return
        }
        val camera = scene.camera
        val x = size.widthPx / 2f + camera.centerOffsetXPx
        val y = size.heightPx / 2f + camera.centerOffsetYPx
        val metersPerPx = WearMapNative.nativeMetersPerPx(camera.lat, camera.zoom, size.tileSizePx)
        val name = WearMapNative.nativeScaleRing(metersPerPx, seenAround(x, y, scene, size), meters)
        val radius = meters[0] / metersPerPx

        ring.rewind()
        for (i in 0 until POINTS) {
            val (px, py) = pointAt(2 * PI * i / POINTS, radius, camera)
            if (i == 0) ring.moveTo(x + px, y + py) else ring.lineTo(x + px, y + py)
        }
        ring.close()
        line.color = lineColor.faded(alpha)
        edge.color = edgeColor.faded(alpha)
        canvas.drawPath(ring, edge)
        canvas.drawPath(ring, line)
        drawText(canvas, name, if (largeFont) LARGE_FONT_SCALE else 1f, fits) { angle ->
            val (px, py) = pointAt(angle, radius, camera)
            x + px to y + py
        }
    }

    // Of the ring on the ground, pixels from the center on the screen, by the angle clockwise from the right.
    private fun pointAt(angle: Double, radiusPx: Double, camera: MapCamera): Pair<Float, Float> {
        val (x, y) = camera.tilt.project(radiusPx * cos(angle), radiusPx * sin(angle))
        return x.toFloat() to y.toFloat()
    }

    private fun drawText(
        canvas: Canvas,
        name: String,
        scale: Float,
        fits: (RectF) -> Boolean,
        at: (Double) -> Pair<Float, Float>,
    ) {
        val fontSize = FONT_DP * density * scale
        text.textSize = fontSize
        text.getFontMetrics(metrics)
        val halfWidth = text.measureText(name) / 2
        val halfHeight = (metrics.descent - metrics.ascent) / 2
        // The text's middle on the ring, or beside it.
        val middle = { place: Place ->
            val (x, y) = at(place.angle)
            val out = if (place.isBeside) 1f else 0f
            val dx = out * cos(place.angle).toFloat() * (halfWidth + edge.strokeWidth)
            x + dx to y + out * sin(place.angle).toFloat() * (halfHeight + edge.strokeWidth)
        }
        val isWhole = { place: Place ->
            val (x, y) = middle(place)
            label.set(x - halfWidth, y - halfHeight, x + halfWidth, y + halfHeight)
            fits(label)
        }
        // Where it is while it fits there: it does not jump as the ring grows.
        if (!isWhole(place)) place = PLACES.firstOrNull(isWhole) ?: PLACES.first()
        val (x, y) = middle(place)
        val baseline = y - (metrics.ascent + metrics.descent) / 2
        halo.textSize = fontSize
        halo.strokeWidth = fontSize * LabelPainter.HALO_STROKE
        halo.color = edge.color
        text.color = line.color
        canvas.drawText(name, x, baseline, halo)
        canvas.drawText(name, x, baseline, text)
    }

    private fun Color.faded(share: Double): Int = copy(alpha = alpha * share.toFloat()).toArgb()

    private fun stroke(width: Float) = Paint(TEXT_FLAGS).apply {
        style = Paint.Style.STROKE
        strokeJoin = Paint.Join.ROUND
        strokeWidth = width
    }

    private companion object {
        const val TEXT_FLAGS = Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG
        const val POINTS = 48
        const val LINE_DP = 1.5f
        const val EDGE_DP = 3f
        const val FONT_DP = 13f

        // wearable's kLargeFontScale.
        const val LARGE_FONT_SCALE = 1.6f
        const val HOLD_TICK_MS = 40L
        const val MS_PER_S = 1000.0

        // Clockwise from the right: below and to the right first, on the ring, then beside one too small to have the
        // text on it clear of the position; the rest of the ring where the screen's edge is near.
        val PLACES = places(45.0, 25.0, 65.0, 5.0) + places(-20.0, -45.0, -70.0, 90.0, 115.0, 135.0, -110.0, -135.0)

        fun places(vararg degrees: Double) = listOf(false, true).flatMap { isBeside ->
            degrees.map { Place(Math.toRadians(it), isBeside) }
        }
    }
}

/** The screen's pixels, and the core's tile at zoom 0. */
internal class MapSize(val widthPx: Int, val heightPx: Int, val tileSizePx: Int)

/**
 * Twice the way from the ring's center, in pixels, to the nearest edge of what is seen of the map, the screen's or the
 * panel's: a ring that fits it is whole, also around a position low on a round screen.
 */
internal fun seenAround(x: Float, y: Float, scene: MapScene, size: MapSize): Double {
    val panelPx = if (scene.camera.centerOffsetXPx > 0) size.widthPx - scene.freeWidthPx else 0f
    val toEdge =
        if (scene.isRoundScreen) {
            size.widthPx / 2f - hypot(x - size.widthPx / 2f, y - size.heightPx / 2f)
        } else {
            min(min(x, size.widthPx - x), min(y, size.heightPx - y))
        }
    return 2.0 * min(toEdge, x - panelPx)
}
