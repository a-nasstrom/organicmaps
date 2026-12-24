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
import kotlin.math.hypot

/**
 * The ring of scale while the user zooms ("Ring of scale" in docs/WEARABLES_FEATURES.md): it lies on the map, its
 * radius a round distance written on it; its room, line and text's place are the core's (wearable/scale_ring.hpp).
 * Render thread only. While the ring holds it asks for no frames, while it fades for each, and for none once it is
 * gone.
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

    // The shown ring's meters, 0 for none, as nativeScaleRing takes and gives them.
    private val meters = DoubleArray(1)

    private var lineColor = Color.Black
    private var edgeColor = Color.White
    private val line = stroke(LINE_DP * density)
    private val edge = stroke(EDGE_DP * density)
    private val text = Paint(TEXT_FLAGS).apply { textAlign = Paint.Align.CENTER }
    private val halo = stroke(0f).apply { textAlign = Paint.Align.CENTER }
    private val metrics = Paint.FontMetrics()
    private val ring = Path()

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
     * Around the followed position, else around the middle of what is seen of the map. Its text keeps clear of what
     * lies over the map, of the [position] and of the way's name, [wayName].
     */
    fun draw(canvas: Canvas, scene: MapScene, size: MapSize, position: FloatArray?, wayName: RectF?) {
        val alpha = if (zoomedAt == 0L) 0.0 else WearMapNative.nativeRingFaderGet(fader)
        if (alpha == 0.0) {
            meters[0] = 0.0
            return
        }
        val camera = scene.camera
        val panelWidth = 1.0 - scene.freeWidthPx / size.widthPx
        val (x, y, side) =
            WearMapNative.nativeScaleRingRoom(
                size.widthPx,
                size.heightPx,
                scene.isRoundScreen,
                panelWidth,
                scene.followedPx,
            )
        val center = floatArrayOf(x.toFloat(), y.toFloat())
        val (lat, lon) = camera.fromScreen(center[0], center[1], size.widthPx, size.heightPx, size.tileSizePx)
        val metersPerPx = WearMapNative.nativeMetersPerPx(lat, camera.zoom, size.tileSizePx)
        val name = WearMapNative.nativeScaleRing(metersPerPx, side, meters)
        val points = toScreen(WearMapNative.nativeScaleRingLine(lat, lon, meters[0], camera.heading), camera, size)

        ring.rewind()
        ring.moveTo(points[0], points[1])
        for (i in 2 until points.size step 2) ring.lineTo(points[i], points[i + 1])
        ring.close()
        line.color = lineColor.faded(alpha)
        edge.color = edgeColor.faded(alpha)
        canvas.drawPath(ring, edge)
        canvas.drawPath(ring, line)

        text.textSize = FONT_DP * density * (if (size.isLargeFont) LARGE_FONT_SCALE else 1f)
        text.getFontMetrics(metrics)
        val screen =
            floatArrayOf(
                size.widthPx.toFloat(),
                size.heightPx.toFloat(),
                if (scene.isRoundScreen) 1f else 0f,
                density,
            )
        val (textX, textY) =
            WearMapNative.nativeScaleRingTextPlace(
                points,
                center[0],
                center[1],
                text.measureText(name),
                metrics.descent - metrics.ascent,
                scene.controls + obstacles(size, center, position, wayName),
                screen,
            )
        drawText(canvas, name, textX, textY)
    }

    // The latitudes and longitudes in turn to the screen's pixels.
    private fun toScreen(ground: DoubleArray, camera: MapCamera, size: MapSize): FloatArray {
        val points = FloatArray(ground.size)
        for (i in ground.indices step 2) {
            camera.toScreen(ground[i], ground[i + 1], size.widthPx, size.heightPx, size.tileSizePx).copyInto(points, i)
        }
        return points
    }

    // Besides the controls, as fours of left, top, right, bottom: the clock, the way's name, and the position when the
    // ring is not around it, where the core keeps off the mark itself.
    private fun obstacles(size: MapSize, center: FloatArray, position: FloatArray?, wayName: RectF?): FloatArray {
        var frames = floatArrayOf(0f, 0f, size.widthPx.toFloat(), CLOCK_HEIGHT_DP * density)
        if (wayName != null) frames += floatArrayOf(wayName.left, wayName.top, wayName.right, wayName.bottom)
        if (position != null && hypot(position[0] - center[0], position[1] - center[1]) > 1) {
            val reach = PositionPainter.REACH_DP * density
            val (x, y) = position
            frames += floatArrayOf(x - reach, y - reach, x + reach, y + reach)
        }
        return frames
    }

    private fun drawText(canvas: Canvas, name: String, x: Float, y: Float) {
        val baseline = y - (metrics.ascent + metrics.descent) / 2
        halo.textSize = text.textSize
        halo.strokeWidth = text.textSize * LabelPainter.HALO_STROKE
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
        const val LINE_DP = 1.5f
        const val EDGE_DP = 3f
        const val FONT_DP = 13f

        // wearable's kLargeFontScale.
        const val LARGE_FONT_SCALE = 1.6f
        const val HOLD_TICK_MS = 40L
        const val MS_PER_S = 1000.0
    }
}

/** The screen's pixels, the core's tile at zoom 0 and the map's text. */
internal class MapSize(val widthPx: Int, val heightPx: Int, val tileSizePx: Int, val isLargeFont: Boolean)
