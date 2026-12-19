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
 * Google Maps shows it: always the dot with a light blue glow, the beam where the watch looks by the compass, and
 * navigating while moving a small arrow at the dot's rim where the user goes (plan step 19).
 */
internal data class PositionMark(
    val lat: Double,
    val lon: Double,
    val accuracyMeters: Double,
    /** Navigating, the small arrow at the dot's rim, degrees clockwise on the screen; null when standing or not. */
    val wayAngle: Float?,
    /** Degrees clockwise on the screen and the half width in degrees, null for none. */
    val beamAngle: Float?,
    val beamHalfWidth: Float,
)

/** Draws a [PositionMark] at screen pixels. Render thread only: paints and paths are reused. */
internal class PositionPainter(private val density: Float) {
    private val radius = RADIUS_DP * density
    private val beamLength = BEAM_LENGTH_DP * density
    private val accuracy = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = ACCURACY_COLOR }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = POSITION_COLOR }
    private val rim =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.WHITE
            // A light blue glow around the rim, as on the user's example.
            setShadowLayer(RIM_GLOW_DP * density, 0f, 0f, RIM_GLOW_COLOR)
        }
    private val wayPaint =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.WHITE
            // A blue blur under it, as on the user's example: seen on a light map without the beam too.
            setShadowLayer(ARROW_BLUR_DP * density, 0f, 0f, POSITION_COLOR)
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
    private val wayArrow =
        Path().apply {
            // A small triangle pointing up, just off the dot's white rim (WayArrow).
            val from = radius + (DOT_RIM_DP + ARROW_GAP_DP) * density
            val length = ARROW_LENGTH_DP * density
            moveTo(0f, -from - length)
            lineTo(length * ARROW_HALF_BASE, -from)
            lineTo(-length * ARROW_HALF_BASE, -from)
            close()
        }

    fun draw(canvas: Canvas, mark: PositionMark, x: Float, y: Float, accuracyRadiusPx: Float) {
        canvas.save()
        canvas.translate(x, y)
        if (accuracyRadiusPx > radius) canvas.drawCircle(0f, 0f, accuracyRadiusPx, accuracy)
        mark.beamAngle?.let { angle ->
            // A sector pointing up, turned to the angle.
            canvas.save()
            canvas.rotate(angle)
            canvas.drawArc(beamRect, -90f - mark.beamHalfWidth, 2 * mark.beamHalfWidth, true, beam)
            canvas.restore()
        }
        canvas.drawCircle(0f, 0f, radius + DOT_RIM_DP * density, rim)
        canvas.drawCircle(0f, 0f, radius, fill)
        mark.wayAngle?.let { angle ->
            canvas.rotate(angle)
            canvas.drawPath(wayArrow, wayPaint)
        }
        canvas.restore()
    }

    private companion object {
        // MyPositionMark: the color, the dot's radius and rim, the beam some six times the dot, the arrow of the way.
        const val POSITION_COLOR = 0xFF1E96F0.toInt()
        const val ACCURACY_COLOR = 0x261E96F0
        const val BEAM_COLOR = 0xD91E96F0.toInt()
        const val RADIUS_DP = 6f
        const val DOT_RIM_DP = 2f
        const val BEAM_LENGTH_DP = 36f
        const val ARROW_GAP_DP = 1f
        const val ARROW_LENGTH_DP = 5.5f
        const val ARROW_HALF_BASE = 0.7f
        const val ARROW_BLUR_DP = 1.5f
        const val RIM_GLOW_DP = 2f
        const val RIM_GLOW_COLOR = 0x991E96F0.toInt()
    }
}
