package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import androidx.compose.ui.graphics.toArgb
import app.organicmaps.wear.core.WearMapNative

/**
 * The user's position by the core's sizes, as on the watchOS app (MapScreen.swift, MyPositionMark): the dot and the
 * arrow's tip beside it where the watch looks; on an outing the arrow where the user goes (wearable::PositionMark).
 * Sizes in dp.
 */
internal data class PositionMark(
    val lat: Double,
    val lon: Double,
    /** 0 without the circle of the accuracy. */
    val accuracyMeters: Double,
    /** 0 for no dot. */
    val dotRadius: Float,
    /** 0 for no arrow. */
    val arrowSize: Float,
    /** From the position to the arrow's middle, along its angle. */
    val arrowOffset: Float,
    /** Degrees clockwise on the screen. */
    val angle: Float,
    /** Of the dot and of the arrow, outside the fill. */
    val edge: Float,
    /** The position lost: dimmed, as the last one known. */
    val isDimmed: Boolean,
)

/** Draws a [PositionMark] at screen pixels. Render thread only: paints and paths are reused. */
internal class PositionPainter(private val density: Float) {
    private val accuracy = Paint(Paint.ANTI_ALIAS_FLAG)
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val rim = Paint(Paint.ANTI_ALIAS_FLAG)
    private val arrowEdge =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeJoin = Paint.Join.ROUND
        }
    private val arrow = Path()

    /** Before the first draw, and as the view changes. */
    fun setColors(palette: Palette) {
        accuracy.color = palette.position.copy(alpha = ACCURACY_ALPHA).toArgb()
        fill.color = palette.position.toArgb()
        rim.color = palette.positionRim.toArgb()
        arrowEdge.color = palette.positionRim.toArgb()
    }

    /** Whether the rectangle leaves the mark at these pixels alone (wearable::screen::IsNameClearOf). */
    fun isClearOf(position: FloatArray?, rect: RectF): Boolean = position == null ||
        WearMapNative.nativeIsNameClearOf(
            position[0],
            position[1],
            REACH_DP * density,
            rect.left,
            rect.top,
            rect.right,
            rect.bottom,
        )

    fun draw(canvas: Canvas, mark: PositionMark, x: Float, y: Float, accuracyRadiusPx: Float) {
        if (mark.isDimmed) {
            canvas.saveLayerAlpha(null, DIMMED_ALPHA)
        } else {
            canvas.save()
        }
        canvas.translate(x, y)
        val radius = mark.dotRadius * density
        val edge = mark.edge * density
        if (accuracyRadiusPx > radius) canvas.drawCircle(0f, 0f, accuracyRadiusPx, accuracy)
        if (radius > 0) {
            canvas.drawCircle(0f, 0f, radius + edge, rim)
            canvas.drawCircle(0f, 0f, radius, fill)
        }
        if (mark.arrowSize > 0) {
            canvas.rotate(mark.angle)
            canvas.translate(0f, -mark.arrowOffset * density)
            setArrow(mark.arrowSize * density)
            // Under the fill: the half of the stroke outside it shows.
            arrowEdge.strokeWidth = 2 * edge
            canvas.drawPath(arrow, arrowEdge)
            canvas.drawPath(arrow, fill)
        }
        canvas.restore()
    }

    // Pointing up around its middle (PositionArrow).
    private fun setArrow(size: Float) {
        arrow.rewind()
        arrow.moveTo(0f, -size)
        arrow.lineTo(size * 0.75f, size * 0.8f)
        arrow.lineTo(0f, size * 0.35f)
        arrow.lineTo(-size * 0.75f, size * 0.8f)
        arrow.close()
    }

    companion object {
        /** The mark around its point, with its edge: no place's name is under it. */
        const val REACH_DP = 12f

        // MyPositionMark: the accuracy's opacity.
        private const val ACCURACY_ALPHA = 0.15f
        private const val DIMMED_ALPHA = 102
    }
}
