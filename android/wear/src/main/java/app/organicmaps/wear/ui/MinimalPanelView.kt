package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.absoluteOffset
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.wrapContentSize
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.toAndroidRectF
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.DpRect
import androidx.compose.ui.unit.DpSize
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import app.organicmaps.wear.R
import app.organicmaps.wear.core.SidePanelNative
import app.organicmaps.wear.route.NavigationState

/**
 * The panel's small form (wearable::screen::MinimalPanel): a round mark at the left over the map with one number, or
 * the next turn as it comes near; its rim fills by the way done. With something wrong all of it takes the state's
 * color. It opens what the panel does. [isRaised] beside the clock, out of the way of what lies over the map lower.
 */
@Composable
internal fun MinimalPanelView(
    state: AppState,
    panel: MinimalPanel,
    isRaised: Boolean,
    links: MapLinks,
    alpha: () -> Float = { 1f },
) {
    val configuration = LocalConfiguration.current
    val hasPages = state.navigator.workout.isRunning
    // Choosing a point, the plate has it.
    val hasMain = hasPages && !state.model.picking.isActive
    val main = if (hasMain) rememberMainAction(R.string.details, links.route).modifier else Modifier
    val color =
        SidePanelNative.nativeMinimalColor(state.view.ordinal, panel.state.ordinal).takeIf { it != 0 }?.let(::Color)
    val track = color?.copy(alpha = TRACK_ALPHA) ?: palette.panelEdge
    val done = color ?: palette.progressDone
    val surface = palette.panel.copy(alpha = if (state.isDarkMap) DARK_ALPHA else LIGHT_ALPHA)
    // The sizes are shares of the screen, as the usual panel's.
    InDensity(Density(configuration.densityDpi / DPI_PER_DP, 1f)) {
        val width = configuration.screenWidthDp.dp
        val left = width * markLeft(isRaised)
        val top = if (isRaised) left else (configuration.screenHeightDp.dp - width * MARK_SIZE) / 2
        KeepNamesOff(state, DpRect(DpOffset(left, top), DpSize(width * MARK_SIZE, width * MARK_SIZE)))
        Box(
            Modifier
                .absoluteOffset(left, top)
                .then(main)
                .size(width * MARK_SIZE)
                .overMap()
                .graphicsLayer { this.alpha = alpha() }
                .clip(CircleShape)
                .background(surface)
                .drawBehind { drawRim(panel.progress?.toFloat(), track, done) }
                .clickable(
                    onClickLabel = stringResource(if (hasPages) R.string.details else R.string.menu),
                    role = Role.Button,
                    onClick = if (hasPages) links.route else links.menu,
                ).told(description(state, panel)),
            contentAlignment = Alignment.Center,
        ) {
            val turn = state.shownTurn
            val shownTurn = panel.turn
            if (panel.state == MinimalPanel.State.WRONG_WAY) {
                Symbol(R.drawable.ic_turn_u_left, done, width * SIGN_ALONE)
            } else if (turn != null && shownTurn != null) {
                TurnContent(turn, shownTurn, color, width, panel.state.isAutoPause)
            } else {
                NumberContent(fieldText(state, panel.main), color, width, panel.state.isAutoPause)
            }
        }
    }
}

// The names of the map are not drawn under the mark.
@Composable
private fun KeepNamesOff(state: AppState, mark: DpRect) {
    val frame = with(LocalDensity.current) { mark.toRect().toAndroidRectF() }
    DisposableEffect(frame) {
        state.model.panelMark = frame
        onDispose { state.model.panelMark = null }
    }
}

// From the top clockwise; without a route a thin edge alone.
private fun DrawScope.drawRim(progress: Float?, track: Color, done: Color) {
    val width = size.width * if (progress == null) EDGE else RIM
    drawCircle(track, (size.width - width) / 2, style = Stroke(width))
    if (progress == null || progress <= 0) return
    drawArc(
        done,
        startAngle = -QUARTER_TURN,
        sweepAngle = FULL_TURN * progress,
        useCenter = false,
        topLeft = Offset(width / 2, width / 2),
        size = Size(size.width - width, size.height - width),
        style = Stroke(width, cap = StrokeCap.Round),
    )
}

// Whether the pause is the automatic one; null without a pause.
private val MinimalPanel.State.isAutoPause: Boolean?
    get() =
        when (this) {
            MinimalPanel.State.PAUSED -> false
            MinimalPanel.State.AUTO_PAUSED -> true
            else -> null
        }

// The usual panel's signs, as high as given without their own margins; the round one a little higher, as there.
@Composable
private fun PauseSign(isAuto: Boolean, height: Dp) {
    val high = if (isAuto) height * ROUND_SIGN else height
    val size = high / (1 - 2 * if (isAuto) AUTO_PAUSE_MARGIN else PAUSE_MARGIN)
    Box(Modifier.size(high).wrapContentSize(unbounded = true)) { PausedSign(isAuto, size) }
}

// The sign with how far the turn is, or alone when it is here; beside it that of a pause.
@Composable
private fun TurnContent(turn: NavigationState, shown: SidePanel.Turn, color: Color?, width: Dp, isAutoPause: Boolean?) {
    val sign =
        width *
            when {
                // Three beside each other: the exit's number, the arrow, the pause.
                isAutoPause != null && turn.roundaboutExit > 0 -> SIGN_AMONG

                shown.isDistanceShown -> SIGN

                else -> SIGN_ALONE
            }
    // The icon's own margin is the gap; the one over it is let out of the middle, or the distance would be at the rim.
    val lift = if (shown.isDistanceShown) sign * SIGN_MARGIN else 0.dp
    Column(Modifier.absoluteOffset(y = -lift), horizontalAlignment = Alignment.CenterHorizontally) {
        Row(verticalAlignment = if (isAutoPause == null) Alignment.Bottom else Alignment.CenterVertically) {
            if (turn.roundaboutExit > 0) {
                PanelText(turn.roundaboutExit.toString(), width.text(DISTANCE), color ?: palette.primaryText)
            }
            Symbol(turn.turn.icon, color ?: palette.turnArrow, sign)
            isAutoPause?.let { PauseSign(it, width * SIDE_PAUSE) }
        }
        if (shown.isDistanceShown) {
            PanelText(
                PlaceTexts.distance(shown.meters),
                width.text(DISTANCE),
                color ?: palette.primaryText,
                width * DISTANCE_ROOM,
            )
        }
    }
}

// In a pause the number is a speed: the pause's sign over it, in place of its unit.
@Composable
private fun NumberContent(text: String, color: Color?, width: Dp, isAutoPause: Boolean?) {
    val (number, unit) = splitUnit(text)
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(width * GAP),
    ) {
        isAutoPause?.let { PauseSign(it, width * PAUSE) }
        PanelText(number, width.text(NUMBER), color ?: palette.primaryText, width * NUMBER_ROOM)
        if (isAutoPause == null && unit.isNotEmpty()) {
            PanelText(unit, width.text(UNIT), color ?: palette.secondaryText, width * NUMBER_ROOM)
        }
    }
}

// For a screen reader one text: what is wrong, then what is shown.
@Composable
private fun description(state: AppState, panel: MinimalPanel): String {
    val wrong =
        when (panel.state) {
            MinimalPanel.State.USUAL -> null
            MinimalPanel.State.REROUTING -> R.string.watch_rerouting
            MinimalPanel.State.POSITION_LOST -> R.string.watch_waiting_for_gps
            MinimalPanel.State.WRONG_WAY -> R.string.watch_turn_around
            MinimalPanel.State.OFF_ROUTE -> R.string.watch_off_route
            MinimalPanel.State.PAUSED -> R.string.watch_paused
            MinimalPanel.State.AUTO_PAUSED -> R.string.watch_auto_pause
        }
    val turn = state.shownTurn
    val shown =
        if (turn != null && panel.turn != null) {
            turnText(LocalContext.current, turn) + ", " + PlaceTexts.distance(panel.turn.meters)
        } else {
            stringResource(panel.main.metric.title) + ", " + fieldText(state, panel.main)
        }
    return listOfNotNull(wrong?.let { stringResource(it) }, shown).joinToString(", ")
}

@Composable
private fun Dp.text(share: Float): TextUnit = with(LocalDensity.current) { (this@text * share).toSp() }

/** Of the screen's width: the least finger's target, 48 dp of the smallest screen's 192. */
internal const val MARK_SIZE = 0.25f

/** Of the screen's width: at the middle of the height, where the circle is the widest, or raised, within it too. */
internal fun markLeft(isRaised: Boolean): Float = if (isRaised) RAISED_LEFT else LEFT

private const val LEFT = 0.02f
private const val RAISED_LEFT = 0.125f

// Darker than the buttons: the red of off the route has to be read on it.
private const val LIGHT_ALPHA = 0.8f
private const val DARK_ALPHA = 0.65f
private const val TRACK_ALPHA = 0.4f
private const val FULL_TURN = 360f
private const val QUARTER_TURN = 90f

// Of the mark's size.
private const val RIM = 0.0625f
private const val EDGE = 0.03f

// Of the screen's width: the texts by their font's size, the icons with their margins.
private const val NUMBER = 0.115f
private const val NUMBER_ROOM = 0.175f
private const val UNIT = 0.041f
private const val GAP = 0.018f
private const val SIGN = 0.13f
private const val SIGN_ALONE = 0.17f
private const val SIGN_AMONG = 0.1f
private const val DISTANCE = 0.054f
private const val DISTANCE_ROOM = 0.16f
private const val PAUSE = 0.056f
private const val SIDE_PAUSE = 0.05f

// Of the icon's size.
private const val SIGN_MARGIN = 0.08f
private const val PAUSE_MARGIN = 5f / 24
private const val AUTO_PAUSE_MARGIN = 2f / 24
