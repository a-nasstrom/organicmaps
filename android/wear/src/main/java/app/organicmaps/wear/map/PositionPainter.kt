package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import androidx.compose.ui.graphics.toArgb

/**
 * The user's position as on the watchOS app (MapScreen.swift, MyPositionMark), over the circle of the accuracy: off
 * navigation the dot in its white rim and the small triangle just off the rim where the watch looks by the compass;
 * navigating while moving the phone's arrow where the user goes, in place of the dot (plan step 19); in the neon views
 * that arrow alone, without the accuracy.
 */
internal data class PositionMark(
    val lat: Double,
    val lon: Double,
    val accuracyMeters: Double,
    val kind: Kind = Kind.DOT,
    /** The arrow's way or the triangle's, degrees clockwise on the screen; null for the dot alone. */
    val angle: Float? = null,
    /** The position lost: dimmed, as the last one known. */
    val isDimmed: Boolean = false,
) {
    /** In the order of the core's (wearable::PositionMark::Kind). */
    enum class Kind { DOT, WAY_ARROW, PLAIN_ARROW }

    companion object {
        /** Before the first fix of a recovered workout, its last journaled position, dimmed, as on watchOS (S11). */
        fun resumed(at: Pair<Double, Double>) = PositionMark(at.first, at.second, accuracyMeters = 0.0, isDimmed = true)

        /** By the core's answer (WearMapNative.nativePositionMark), on a map turned by [mapHeading]. */
        fun of(
            mark: DoubleArray,
            at: Pair<Double, Double>,
            accuracyMeters: Float,
            mapHeading: Double,
            isLost: Boolean,
        ) = PositionMark(
            lat = at.first,
            lon = at.second,
            accuracyMeters = accuracyMeters.toDouble(),
            kind = Kind.entries[mark[0].toInt()],
            angle = mark[1].takeIf { it >= 0 }?.let { (it - mapHeading).toFloat() },
            isDimmed = isLost,
        )
    }
}

/** Draws a [PositionMark] at screen pixels. Render thread only: paints and paths are reused. */
internal class PositionPainter(private val density: Float) {
    private val radius = RADIUS_DP * density
    private val accuracy = Paint(Paint.ANTI_ALIAS_FLAG)
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val rim = Paint(Paint.ANTI_ALIAS_FLAG)
    private val outline =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = ARROW_OUTLINE_DP * density
            strokeJoin = Paint.Join.ROUND
        }
    private val plainEdge =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            // Under the fill: half of it shows, a hairline.
            strokeWidth = 2 * PLAIN_EDGE_DP * density
            strokeJoin = Paint.Join.ROUND
        }
    private val lookEdge =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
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

    /** Before the first draw, and as the view changes. */
    fun setColors(palette: Palette) {
        val color = palette.position.toArgb()
        accuracy.color = palette.position.copy(alpha = ACCURACY_ALPHA).toArgb()
        fill.color = color
        lookEdge.color = color
        rim.color = palette.positionRim.toArgb()
        outline.color = palette.positionRim.toArgb()
        plainEdge.color = palette.positionRim.toArgb()
    }

    fun draw(canvas: Canvas, mark: PositionMark, x: Float, y: Float, accuracyRadiusPx: Float) {
        if (mark.isDimmed) {
            canvas.saveLayerAlpha(null, DIMMED_ALPHA)
        } else {
            canvas.save()
        }
        canvas.translate(x, y)
        val isPlain = mark.kind == PositionMark.Kind.PLAIN_ARROW
        if (accuracyRadiusPx > radius && !isPlain) canvas.drawCircle(0f, 0f, accuracyRadiusPx, accuracy)
        val angle = mark.angle
        if (isPlain && angle != null) {
            canvas.rotate(angle)
            canvas.drawPath(arrow, plainEdge)
            canvas.drawPath(arrow, fill)
        } else if (mark.kind == PositionMark.Kind.WAY_ARROW && angle != null) {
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
                canvas.drawPath(look, rim)
                canvas.restore()
            }
            canvas.drawCircle(0f, 0f, radius + DOT_RIM_DP * density, rim)
            canvas.drawCircle(0f, 0f, radius, fill)
        }
        canvas.restore()
    }

    companion object {
        /** The mark around its point, with its rim: no place's name is under it. */
        const val REACH_DP = 12f

        // MyPositionMark: the accuracy's opacity, the dot's radius, the triangle about half the dot, the arrow 1.5
        // times it.
        private const val ACCURACY_ALPHA = 0.15f
        private const val RADIUS_DP = 6f
        private const val DOT_RIM_DP = 2f
        private const val LOOK_GAP_DP = 1.5f
        private const val LOOK_WIDTH_DP = 6f
        private const val LOOK_HEIGHT_DP = 7.5f
        private const val LOOK_NOTCH_DP = 1.5f
        private const val LOOK_EDGE_DP = 1f
        private const val ARROW_SIZE = 1.5f
        private const val PLAIN_EDGE_DP = 0.5f
        private const val ARROW_OUTLINE_DP = 2.5f
        private const val DIMMED_ALPHA = 102
    }
}
