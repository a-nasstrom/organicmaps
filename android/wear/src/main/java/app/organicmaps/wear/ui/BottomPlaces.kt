package app.organicmaps.wear.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.dp
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.sin

/**
 * The places of the buttons around the bar at the bottom ([Lens]), from the middle of a [screen] so wide: the
 * main button at the right, and midway between them and the buttons at the top ([TopPlaces]) the
 * arrows to the trails beside. Along the rim of a round watch; over the strip and at the sides of a square one.
 */
internal data class BottomPlaces(
    private val screen: Dp,
    private val isRound: Boolean,
    private val target: Dp,
    private val circle: Dp = MAP_CIRCLE,
    private val gap: Dp = 4.dp,
) {
    /** A button's target, and from its middle to that of what is drawn. */
    data class Place(val target: DpOffset, val shift: DpOffset)

    private val radius = screen / 2

    /** The middle of the main button. */
    val start: DpOffset = (radius - RIM_BUTTON / 2 - RIM_GAP).let { reach ->
        if (isRound) {
            along(START_ANGLE, reach)
        } else {
            DpOffset(reach, radius - lensHeight(screen, isRound = false, lines = 2) - RIM_BUTTON / 2 - STRIP_GAP)
        }
    }

    val next: Place = place()

    /** Right of the panel at the left, where there is one. */
    fun previous(panelWidth: Dp = 0.dp): Place {
        val y = next.target.y
        val target = maxOf(-next.target.x, panelWidth - radius + target / 2)
        val drawn = maxOf(-next.target.x - next.shift.x, panelWidth - radius + circle / 2 + gap)
        return Place(DpOffset(target, y), DpOffset(drawn - target, next.shift.y))
    }

    private fun place(): Place {
        val top = TopPlaces(screen, screen, isRound, target, circle, gap).right - DpOffset(radius, radius)
        val targetReach = radius - target / 2
        val circleReach = radius - circle / 2 - gap
        if (!isRound) {
            val at = DpOffset(targetReach, (top.y + start.y) / 2)
            return Place(at, DpOffset(circleReach - targetReach, 0.dp))
        }
        val angle = (atan2(top.x.value, -top.y.value) + START_ANGLE) / 2
        val at = along(angle, targetReach)
        return Place(at, along(angle, circleReach) - at)
    }

    // The angle is clockwise from 12 o'clock.
    private fun along(angle: Float, reach: Dp) = DpOffset(reach * sin(angle), reach * -cos(angle))

    private companion object {
        // Over the lens's ends.
        const val START_ANGLE = (122 * PI / 180).toFloat()
        val STRIP_GAP = 1.dp
    }
}

@Composable
internal fun rememberBottomPlaces(screen: Dp): BottomPlaces {
    val isRound = LocalConfiguration.current.isScreenRound
    val target = touchTarget()
    return remember(screen, isRound, target) { BottomPlaces(screen, isRound, target) }
}

/** A [Lens] for so many [lines]; [share] of it has risen from the screen's edge, its place for the map is whole. */
internal class LensPlace(val screen: Dp, val lines: Int, val share: () -> Float = { 1f })
