package app.organicmaps.wear.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.dp
import kotlin.math.PI
import kotlin.math.asin
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.sin

/**
 * The places of the menu, at the left, and of "my position", at the right: along the rim of a round watch, 45 degrees
 * from 12 o'clock or nearer to it where the watch is small, so that the zoom button and what it opens follow down the
 * rim (wearable::screen::GetZoomDial); in the corners of a square one. The targets, [target] wide, are whole on the
 * screen; what is drawn in them, [circle] wide, is [gap] from the edge.
 */
internal data class TopPlaces(
    private val width: Dp,
    private val height: Dp,
    private val isRound: Boolean,
    private val target: Dp,
    private val circle: Dp = MAP_CIRCLE,
    private val gap: Dp = 4.dp,
) {
    private val radius = min(width.value, height.value) / 2
    private val targetReach = radius - target.value / 2
    private val circleReach = radius - circle.value / 2 - gap.value

    /** The middle of the target at the right. */
    val right: DpOffset = at(targetReach)
    val left = DpOffset(width - right.x, right.y)

    /** From it to the middle of what is drawn. */
    val rightShift: DpOffset = at(circleReach) - right
    val leftShift = DpOffset(-rightShift.x, rightShift.y)

    /** Right under what is drawn at the right. */
    val under: Dp = right.y + rightShift.y + circle / 2 + UNDER_GAP

    private fun at(reach: Float): DpOffset {
        if (!isRound) return DpOffset(width - (radius - reach).dp, (radius - reach).dp)
        val step = 2 * asin(target.value / 2 / targetReach)
        val angle = min(PI.toFloat() / 4, PI.toFloat() / 2 - step * 3 / 2)
        return DpOffset(width / 2 + (reach * sin(angle)).dp, height / 2 - (reach * cos(angle)).dp)
    }
}

private val UNDER_GAP = 2.dp

@Composable
internal fun rememberTopPlaces(width: Dp, height: Dp): TopPlaces {
    val isRound = LocalConfiguration.current.isScreenRound
    val target = touchTarget()
    return remember(width, height, isRound, target) { TopPlaces(width, height, isRound, target) }
}
