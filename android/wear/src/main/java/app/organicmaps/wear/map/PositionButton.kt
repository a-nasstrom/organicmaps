package app.organicmaps.wear.map

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.view.View

/**
 * The position button, as on watchOS (MapScreen.swift, locationButton and CompassNeedle): a compass needle, red north
 * and white south in two tones each, pointing where the north is whichever way the map is turned; with the compass
 * off, the location arrow, filled while the map follows the position.
 */
internal class PositionButton(context: Context) : View(context) {
    private val density = resources.displayMetrics.density
    private val background = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = BACKGROUND }
    private val facet = Paint(Paint.ANTI_ALIAS_FLAG)
    private val arrowFill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = ARROW }
    private val arrowLine =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = ARROW
            style = Paint.Style.STROKE
            strokeWidth = ARROW_LINE_DP * density
            strokeJoin = Paint.Join.ROUND
        }
    private val path = Path()

    /** Degrees clockwise of the north from the watch's top. */
    var north = 0f
        set(value) {
            field = value
            invalidate()
        }

    var showsCompass = true
        set(value) {
            field = value
            invalidate()
        }

    var isFollowing = false
        set(value) {
            field = value
            invalidate()
        }

    override fun onDraw(canvas: Canvas) {
        val cx = width / 2f
        val cy = height / 2f
        // A small circle in the middle of the 48 dp to touch, as the watch's toolbar buttons.
        canvas.drawCircle(cx, cy, VISUAL_DP / 2 * density, background)
        if (showsCompass) drawNeedle(canvas, cx, cy) else drawArrow(canvas, cx, cy)
    }

    private fun drawNeedle(canvas: Canvas, cx: Float, cy: Float) {
        val halfWidth = NEEDLE_WIDTH_DP / 2 * density
        val halfHeight = NEEDLE_HEIGHT_DP / 2 * density
        canvas.save()
        canvas.translate(cx, cy)
        canvas.rotate(north)
        // A quarter of the needle: from its tip to the middle, on one side of its axis.
        for ((sign, isLeft) in listOf(-1f to true, -1f to false, 1f to true, 1f to false)) {
            facet.color =
                when {
                    sign < 0 && isLeft -> NORTH_LIGHT
                    sign < 0 -> NORTH_DARK
                    isLeft -> SOUTH_DARK
                    else -> SOUTH_LIGHT
                }
            path.rewind()
            path.moveTo(0f, sign * halfHeight)
            path.lineTo(if (isLeft) -halfWidth else halfWidth, 0f)
            path.lineTo(0f, 0f)
            path.close()
            canvas.drawPath(path, facet)
        }
        canvas.restore()
    }

    // SF Symbols' location: an arrow pointing up and right.
    private fun drawArrow(canvas: Canvas, cx: Float, cy: Float) {
        val size = ARROW_SIZE_DP * density
        path.rewind()
        path.moveTo(cx + size, cy - size)
        path.lineTo(cx - size, cy - size * 0.1f)
        path.lineTo(cx - size * 0.05f, cy + size * 0.05f)
        path.lineTo(cx + size * 0.1f, cy + size)
        path.close()
        canvas.drawPath(path, if (isFollowing) arrowFill else arrowLine)
    }

    private companion object {
        // CompassNeedle's shape and colors, smaller: the button sits over the map.
        const val VISUAL_DP = 32f
        const val NEEDLE_WIDTH_DP = 6f
        const val NEEDLE_HEIGHT_DP = 20f
        const val NORTH_LIGHT = 0xFFF0574A.toInt()
        const val NORTH_DARK = 0xFFC9382B.toInt()
        const val SOUTH_DARK = 0xFFC7C7C7.toInt()
        const val SOUTH_LIGHT = 0xFFF5F5F5.toInt()
        const val BACKGROUND = 0xB3202020.toInt()
        const val ARROW = 0xFFFFFFFF.toInt()
        const val ARROW_SIZE_DP = 6f
        const val ARROW_LINE_DP = 1.5f
    }
}
