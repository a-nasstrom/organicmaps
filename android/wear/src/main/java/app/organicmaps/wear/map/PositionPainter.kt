package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path

/**
 * The user's position as on the watchOS app (MapScreen.swift, MyPositionMark), over the circle of the accuracy: off
 * navigation the dot in its white rim and the small triangle just off the rim where the watch looks by the compass;
 * navigating while moving the phone's arrow where the user goes, in place of the dot (plan step 19).
 */
internal data class PositionMark(
    val lat: Double,
    val lon: Double,
    val accuracyMeters: Double,
    /** Navigating while moving: the arrow in place of the dot. */
    val isWayArrow: Boolean,
    /** The arrow's way or the triangle's, degrees clockwise on the screen; null for the dot alone. */
    val angle: Float?,
    /** The position lost: dimmed, as the last one known. */
    val isDimmed: Boolean = false,
)

/** Draws a [PositionMark] at screen pixels. Render thread only: paints and paths are reused. */
internal class PositionPainter(private val density: Float) {
    private val radius = RADIUS_DP * density
    private val accuracy = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = ACCURACY_COLOR }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = POSITION_COLOR }
    private val white = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.WHITE }
    private val outline =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.WHITE
            style = Paint.Style.STROKE
            strokeWidth = ARROW_OUTLINE_DP * density
            strokeJoin = Paint.Join.ROUND
        }
    private val lookEdge =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = POSITION_COLOR
            style = Paint.Style.STROKE
            // Drawn under the white fill: half of it shows around the triangle.
            strokeWidth = 2 * LOOK_EDGE_DP * density
            strokeJoin = Paint.Join.ROUND
        }
    private val arrow =
        Path().apply {
            // The phone's arrow, pointing up around its middle (PositionArrow).
            val size = radius * ARROW_SIZE
            moveTo(0f, -size)
            lineTo(size * 0.75f, size * 0.8f)
            lineTo(0f, size * 0.35f)
            lineTo(-size * 0.75f, size * 0.8f)
            close()
        }
    private val look =
        Path().apply {
            // Pointing up, its base just off the white rim and notched, so that its tip reads at any angle
            // (LookTriangle).
            val base = -(RADIUS_DP + DOT_RIM_DP + LOOK_GAP_DP) * density
            val halfWidth = LOOK_WIDTH_DP / 2 * density
            moveTo(0f, base - LOOK_HEIGHT_DP * density)
            lineTo(halfWidth, base)
            lineTo(0f, base - LOOK_NOTCH_DP * density)
            lineTo(-halfWidth, base)
            close()
        }

    fun draw(canvas: Canvas, mark: PositionMark, x: Float, y: Float, accuracyRadiusPx: Float) {
        if (mark.isDimmed) {
            canvas.saveLayerAlpha(null, DIMMED_ALPHA)
        } else {
            canvas.save()
        }
        canvas.translate(x, y)
        if (accuracyRadiusPx > radius) canvas.drawCircle(0f, 0f, accuracyRadiusPx, accuracy)
        val angle = mark.angle
        if (mark.isWayArrow && angle != null) {
            canvas.rotate(angle)
            // The white outline over the fill, as PositionArrow's stroke over its background.
            canvas.drawPath(arrow, fill)
            canvas.drawPath(arrow, outline)
        } else {
            if (angle != null) {
                canvas.save()
                canvas.rotate(angle)
                // White on a thin blue edge: white reads on the dark map and over the route's line, the edge on the
                // light map.
                canvas.drawPath(look, lookEdge)
                canvas.drawPath(look, white)
                canvas.restore()
            }
            canvas.drawCircle(0f, 0f, radius + DOT_RIM_DP * density, white)
            canvas.drawCircle(0f, 0f, radius, fill)
        }
        canvas.restore()
    }

    private companion object {
        // MyPositionMark: the color, the dot's radius, the triangle about half the dot, the arrow 1.5 times it.
        const val POSITION_COLOR = 0xFF1E96F0.toInt()
        const val ACCURACY_COLOR = 0x261E96F0
        const val RADIUS_DP = 6f
        const val DOT_RIM_DP = 2f
        const val LOOK_GAP_DP = 1.5f
        const val LOOK_WIDTH_DP = 6f
        const val LOOK_HEIGHT_DP = 7.5f
        const val LOOK_NOTCH_DP = 1.5f
        const val LOOK_EDGE_DP = 1f
        const val ARROW_SIZE = 1.5f
        const val ARROW_OUTLINE_DP = 2.5f
        const val DIMMED_ALPHA = 102
    }
}
