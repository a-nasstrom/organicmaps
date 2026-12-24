package app.organicmaps.wear.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.BasicSwipeToDismissBox
import androidx.wear.compose.foundation.rememberSwipeToDismissBoxState
import app.organicmaps.wear.R
import app.organicmaps.wear.route.StartCountdown

/**
 * 3, 2, 1 over the whole screen before an outing, as StartCountdownScreen in the watchOS app: a tap or the watch's
 * extra button starts it at once, Back or a swipe away does not start it.
 */
@Composable
internal fun StartCountdownScreen(countdown: StartCountdown) {
    val shown = countdown.shown ?: return
    BackHandler(onBack = countdown::cancel)
    BasicSwipeToDismissBox(onDismissed = countdown::cancel, state = rememberSwipeToDismissBoxState()) { isBackground ->
        if (!isBackground) Number(shown, countdown::skip)
    }
}

@Composable
private fun Number(shown: StartCountdown.Shown, onSkip: () -> Unit) {
    val action = rememberMainAction(R.string.p2p_start, onSkip)
    val size = LocalConfiguration.current.screenWidthDp.dp * NUMBER_SHARE
    val (track, left) = palette.panelEdge to palette.good
    Box(
        Modifier
            .fillMaxSize()
            .background(palette.panel)
            .drawBehind {
                val width = this.size.minDimension * RIM_SHARE
                // Inside the clock at the top.
                val side = this.size.minDimension * RING_SHARE
                val corner = Offset((this.size.width - side) / 2, (this.size.height - side) / 2)
                drawCircle(track, side / 2, style = Stroke(width))
                val angle = FULL_TURN * shown.ringShare
                drawArc(
                    left,
                    -90f,
                    angle,
                    false,
                    corner,
                    Size(side, side),
                    style = Stroke(width, cap = StrokeCap.Round),
                )
            }.then(action.modifier)
            .clickable(
                interactionSource = remember { MutableInteractionSource() },
                indication = null,
                onClickLabel = stringResource(R.string.p2p_start),
                role = Role.Button,
                onClick = onSkip,
            ).semantics(mergeDescendants = true) { liveRegion = LiveRegionMode.Assertive },
        contentAlignment = Alignment.Center,
    ) {
        PanelText(shown.number.toString(), with(LocalDensity.current) { size.toSp() }, palette.primaryText)
    }
}

private const val NUMBER_SHARE = 0.5f
private const val RIM_SHARE = 0.035f
private const val RING_SHARE = 0.78f
private const val FULL_TURN = 360f
