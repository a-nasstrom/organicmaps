package app.organicmaps.wear.ui

import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Outline
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.sqrt

/**
 * In a box as wide as the round screen and at its bottom, what is right of the panel, [left] wide: its lower side goes
 * along the rim, as the system's EdgeButton does under the whole screen. As far from the rim as from the panel, every
 * corner round.
 */
internal data class RimShape(private val left: Dp, private val gap: Dp, private val corner: Dp) : Shape {
    override fun createOutline(size: Size, layoutDirection: LayoutDirection, density: Density): Outline =
        with(density) { Outline.Generic(path(size, left.toPx() + gap.toPx(), gap.toPx(), corner.toPx())) }

    // The rounded shape is the one so much smaller, with a circle of the corners going around it: at its own three
    // corners are the middles of the round ones.
    private fun path(size: Size, start: Float, gap: Float, corner: Float) = Path().apply {
        val middle = Offset(size.width / 2, size.height - size.width / 2)
        val rim = size.width / 2 - gap
        val inner = rim - corner
        val x = start + corner
        val right = Offset(middle.x + reach(inner, corner - middle.y), corner)
        val bottom = Offset(x, middle.y + reach(inner, x - middle.x))
        val from = angle(right - middle)
        val to = angle(bottom - middle)
        arcTo(Rect(Offset(x, corner), corner), LEFT, UP - LEFT, forceMoveTo = true)
        arcTo(Rect(right, corner), UP, from + FULL - UP, forceMoveTo = false)
        arcTo(Rect(middle, rim), from, to - from, forceMoveTo = false)
        arcTo(Rect(bottom, corner), to, LEFT - to, forceMoveTo = false)
        close()
    }

    private fun reach(radius: Float, aside: Float) = sqrt((radius * radius - aside * aside).coerceAtLeast(0f))

    private fun angle(offset: Offset) = (atan2(offset.y, offset.x) * LEFT / PI).toFloat()

    // Degrees clockwise from the right.
    private companion object {
        const val LEFT = 180f
        const val UP = 270f
        const val FULL = 360f
    }
}
