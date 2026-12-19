package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RadialGradient
import android.graphics.RectF
import android.graphics.Shader

/**
 * The user's position as on the watchOS app (MapScreen.swift, MyPositionMark), over the circle of the accuracy, as
 * Google Maps shows it: off navigation the dot in its white rim and the beam where the watch looks by the compass;
 * navigating while moving the phone's arrow where the user goes, in place of the dot (plan step 19).
 */
internal data class PositionMark(
    val lat: Double,
    val lon: Double,
    val accuracyMeters: Double,
    /** Navigating while moving, the arrow in place of the dot, degrees clockwise on the screen; null for the dot. */
    val wayAngle: Float?,
    /** Degrees clockwise on the screen and the half width in degrees, null for none. */
    val beamAngle: Float?,
    val beamHalfWidth: Float,
    /** The position lost: dimmed, as the last one known. */
    val isDimmed: Boolean = false,
)

/** Draws a [PositionMark] at screen pixels. Render thread only: paints and paths are reused. */
internal class PositionPainter(private val density: Float) {
    private val radius = RADIUS_DP * density
    private val beamLength = BEAM_LENGTH_DP * density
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
    private val beam =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            // Fading out from the dot, as Google Maps' beam.
            shader =
                RadialGradient(
                    0f,
                    0f,
                    beamLength,
                    intArrayOf(BEAM_COLOR, BEAM_COLOR, BEAM_COLOR and 0x00FFFFFF),
                    floatArrayOf(0f, radius / beamLength, 1f),
                    Shader.TileMode.CLAMP,
                )
        }
    private val beamRect = RectF(-beamLength, -beamLength, beamLength, beamLength)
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

    fun draw(canvas: Canvas, mark: PositionMark, x: Float, y: Float, accuracyRadiusPx: Float) {
        if (mark.isDimmed) {
            canvas.saveLayerAlpha(null, DIMMED_ALPHA)
        } else {
            canvas.save()
        }
        canvas.translate(x, y)
        if (accuracyRadiusPx > radius) canvas.drawCircle(0f, 0f, accuracyRadiusPx, accuracy)
        val wayAngle = mark.wayAngle
        if (wayAngle != null) {
            canvas.rotate(wayAngle)
            // The white outline over the fill, as PositionArrow's stroke over its background.
            canvas.drawPath(arrow, fill)
            canvas.drawPath(arrow, outline)
        } else {
            mark.beamAngle?.let { angle ->
                // A sector pointing up, turned to the angle.
                canvas.save()
                canvas.rotate(angle)
                canvas.drawArc(beamRect, -90f - mark.beamHalfWidth, 2 * mark.beamHalfWidth, true, beam)
                canvas.restore()
            }
            canvas.drawCircle(0f, 0f, radius + DOT_RIM_DP * density, white)
            canvas.drawCircle(0f, 0f, radius, fill)
        }
        canvas.restore()
    }

    private companion object {
        // MyPositionMark: the color, the dot's radius, the beam some six times the dot, the arrow 1.5 times it.
        const val POSITION_COLOR = 0xFF1E96F0.toInt()
        const val ACCURACY_COLOR = 0x261E96F0
        const val BEAM_COLOR = 0xD91E96F0.toInt()
        const val RADIUS_DP = 6f
        const val DOT_RIM_DP = 2f
        const val BEAM_LENGTH_DP = 36f
        const val ARROW_SIZE = 1.5f
        const val ARROW_OUTLINE_DP = 2.5f
        const val DIMMED_ALPHA = 102
    }
}
