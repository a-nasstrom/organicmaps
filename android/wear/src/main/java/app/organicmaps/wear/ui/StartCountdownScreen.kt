package app.organicmaps.wear.ui

import android.animation.ValueAnimator
import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.EnterTransition
import androidx.compose.animation.ExitTransition
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.EaseOut
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.MutableTransitionState
import androidx.compose.animation.core.rememberTransition
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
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
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.text
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.BasicSwipeToDismissBox
import androidx.wear.compose.foundation.LocalReduceMotion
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
    CoversMap()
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
    val isStill = LocalReduceMotion.current || !ValueAnimator.areAnimatorsEnabled()
    val share = remember { Animatable(shown.ringShare) }
    LaunchedEffect(shown, isStill) {
        if (isStill) {
            share.snapTo(shown.ringShare)
        } else {
            // To what the next number begins with, by its time: the ring never stands still.
            val next = shown.ringShare * (shown.number - 1) / shown.number
            share.animateTo(next, tween((shown.nextSeconds * MS_PER_S).toInt(), easing = LinearEasing))
        }
    }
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
                val angle = FULL_TURN * share.value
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
        ChangingNumber(shown.number, isStill) { number ->
            // The outline is around the text: fading, it would be cut.
            Box(Modifier.padding(size * OUTLINE_SHARE)) {
                PanelText(number.toString(), with(LocalDensity.current) { size.toSp() }, palette.primaryText)
            }
        }
    }
}

// Each number, the first too, grows out of its half and fades in as the one before goes the same way back.
@Composable
private fun ChangingNumber(number: Int, isStill: Boolean, content: @Composable (Int) -> Unit) {
    val state = remember { MutableTransitionState(if (isStill) number else null) }
    state.targetState = number
    rememberTransition(state, label = "number").AnimatedContent(
        // One number for a screen reader while two are seen.
        modifier = Modifier.clearAndSetSemantics { text = AnnotatedString(number.toString()) },
        transitionSpec = {
            val change =
                if (isStill) {
                    EnterTransition.None togetherWith ExitTransition.None
                } else {
                    val spec = tween<Float>(NUMBER_MS, easing = EaseOut)
                    fadeIn(spec) + scaleIn(spec, NUMBER_SCALE) togetherWith
                        fadeOut(spec) + scaleOut(spec, NUMBER_SCALE)
                }
            // Not cut by the size of the other.
            change using null
        },
        contentAlignment = Alignment.Center,
    ) { shown -> if (shown != null) content(shown) }
}

private const val OUTLINE_SHARE = 0.1f
private const val NUMBER_MS = 300
private const val NUMBER_SCALE = 0.5f
private const val MS_PER_S = 1000
private const val NUMBER_SHARE = 0.5f
private const val RIM_SHARE = 0.035f
private const val RING_SHARE = 0.78f
private const val FULL_TURN = 360f
