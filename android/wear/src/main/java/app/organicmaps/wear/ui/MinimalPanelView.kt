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
 * The panel's small form (wearable::screen::MinimalPanel): a round mark at the top left over the map, in the menu
 * button's place, with one number, or the next turn as it comes near; its rim fills by the way done. With something
 * wrong all of it takes the state's color, and the state's sign is there for those who do not see it. It opens what the
 * panel does.
 */
@Composable
internal fun MinimalPanelView(state: AppState, panel: MinimalPanel, links: MapLinks, alpha: () -> Float = { 1f }) {
    val configuration = LocalConfiguration.current
    val hasPages = state.navigator.workout.isRunning
    // Choosing a point, the plate has it.
    val hasMain = hasPages && !state.model.picking.isActive && state.openCard !is OpenCard.MissedStop
    val main = if (hasMain) rememberMainAction(R.string.details, links.route).modifier else Modifier
    val color =
        SidePanelNative.nativeMinimalColor(state.view.ordinal, panel.state.ordinal).takeIf { it != 0 }?.let(::Color)
    val track = color?.copy(alpha = TRACK_ALPHA) ?: palette.panelEdge
    val done = color ?: palette.progressDone
    val surface = palette.panel.copy(alpha = if (state.isDarkMap) DARK_ALPHA else LIGHT_ALPHA)
    // The sizes are shares of the screen, as the usual panel's.
    InDensity(Density(configuration.densityDpi / DPI_PER_DP, 1f)) {
        val width = configuration.screenWidthDp.dp
        val place = width * MARK_PLACE
        KeepNamesOff(state, DpRect(DpOffset(place, place), DpSize(width * MARK_SIZE, width * MARK_SIZE)))
        Box(
            Modifier
                .absoluteOffset(place, place)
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
            Content(state, panel, color, width)
        }
    }
}

@Composable
private fun Content(state: AppState, panel: MinimalPanel, color: Color?, width: Dp) {
    val turn = state.shownTurn
    val signColor = color ?: palette.primaryText
    if (panel.isSignAlone) {
        panel.state.sign?.let { Symbol(it.icon, signColor, width * SIGN_ALONE) }
    } else if (panel.metersToRoute != null) {
        SignOverDistance(width * DISTANCE_LIFT, panel.metersToRoute, color, width) {
            Box(Modifier.size(width * SIGN), contentAlignment = Alignment.Center) {
                panel.state.sign?.let { Symbol(it.icon, signColor, width * WARNING) }
            }
        }
    } else if (turn != null && panel.turn != null) {
        TurnContent(turn, panel.turn, color, width, panel.state)
    } else {
        NumberContent(fieldText(state, panel.main), color, width, panel.state)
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

// Its margins are of the icon's size, a round one is a little higher, as on the usual panel.
private class StateSign(val icon: Int, val margin: Float, val scale: Float = 1f)

// What is told by the color, for those who do not see it; null in the usual state. The notice's sign of a route built
// again has an arrow, which would be read here, without its words, as a turn: the round arrows, as on watchOS.
private val MinimalPanel.State.sign: StateSign?
    get() =
        when (this) {
            MinimalPanel.State.USUAL -> null
            MinimalPanel.State.REROUTING -> StateSign(R.drawable.ic_update, margin = 1.7f / 24, ROUND_SIGN)
            MinimalPanel.State.POSITION_LOST -> StateSign(R.drawable.ic_location_off, margin = 1f / 24, ROUND_SIGN)
            MinimalPanel.State.WRONG_WAY -> StateSign(R.drawable.ic_turn_u_left, margin = 2f / 24)
            MinimalPanel.State.OFF_ROUTE -> StateSign(R.drawable.ic_error, margin = 3f / 24)
            MinimalPanel.State.PAUSED -> StateSign(R.drawable.ic_pause, margin = 5f / 24)
            MinimalPanel.State.AUTO_PAUSED -> StateSign(R.drawable.ic_pause_auto, margin = 2f / 24, ROUND_SIGN)
        }

// As high as given without its own margins.
@Composable
private fun SmallSign(sign: StateSign, height: Dp, color: Color) {
    val high = height * sign.scale
    Box(Modifier.size(high).wrapContentSize(unbounded = true)) {
        Symbol(sign.icon, color, high / (1 - 2 * sign.margin))
    }
}

// The sign with how far the turn is, or alone when it is here; beside it the state's.
@Composable
private fun TurnContent(
    turn: NavigationState,
    shown: SidePanel.Turn,
    color: Color?,
    width: Dp,
    state: MinimalPanel.State,
) {
    val beside = state.sign
    val sign =
        width *
            when {
                // Three beside each other: the exit's number, the arrow, the state's.
                beside != null && turn.roundaboutExit > 0 -> SIGN_AMONG

                beside != null -> if (shown.isDistanceShown) SIGN_BESIDE else SIGN

                shown.isDistanceShown -> SIGN

                else -> SIGN_ALONE
            }
    // Two beside each other are as wide as the distance.
    val lift = if (beside == null) DISTANCE_LIFT else BESIDE_LIFT
    SignOverDistance(width * lift, shown.meters.takeIf { shown.isDistanceShown }, color, width) {
        Row(verticalAlignment = if (beside == null) Alignment.Bottom else Alignment.CenterVertically) {
            if (turn.roundaboutExit > 0) {
                PanelText(turn.roundaboutExit.toString(), width.text(DISTANCE), color ?: palette.primaryText)
            }
            Symbol(turn.turn.icon, color ?: palette.turnArrow, sign)
            beside?.let { SmallSign(it, width * SIDE_STATE, color ?: palette.primaryText) }
        }
    }
}

@Composable
private fun SignOverDistance(lift: Dp, meters: Double?, color: Color?, width: Dp, sign: @Composable () -> Unit) {
    val up = if (meters != null) lift else 0.dp
    // The icon's own margin is the gap.
    Column(Modifier.absoluteOffset(y = -up), horizontalAlignment = Alignment.CenterHorizontally) {
        sign()
        if (meters != null) {
            PanelText(
                PlaceTexts.distance(meters),
                width.text(DISTANCE),
                color ?: palette.primaryText,
                width * DISTANCE_ROOM,
            )
        }
    }
}

// The state's sign is over the number, in place of its unit: the core gives it so over a speed only.
@Composable
private fun NumberContent(text: String, color: Color?, width: Dp, state: MinimalPanel.State) {
    val sign = state.sign
    val (number, unit) = splitUnit(text)
    val (size, room) = if (sign == null) NUMBER to NUMBER_ROOM else SIGNED_NUMBER to SIGNED_ROOM
    Column(
        Modifier.absoluteOffset(y = if (sign == null) 0.dp else -width * NUMBER_LIFT),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(width * GAP),
    ) {
        sign?.let { SmallSign(it, width * STATE, color ?: palette.primaryText) }
        PanelText(number, width.text(size), color ?: palette.primaryText, width * room)
        if (sign == null && unit.isNotEmpty()) {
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
    val wayBack = panel.metersToRoute?.let(PlaceTexts::distance)
    return listOfNotNull(wrong?.let { stringResource(it) }, wayBack, shown).joinToString(", ")
}

@Composable
private fun Dp.text(share: Float): TextUnit = with(LocalDensity.current) { (this@text * share).toSp() }

/** Of the screen's width: the least finger's target, 48 dp of the smallest screen's 192. */
internal const val MARK_SIZE = 0.25f

/** Of the screen's width: from its left and its top, by the circle's rim beside the clock. */
internal const val MARK_PLACE = 0.125f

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

// Under a sign the wide number is lower, where the circle is narrower: smaller, and both a little higher than the
// middle, for the rim to be as far from the one as from the other.
private const val SIGNED_NUMBER = 0.105f
private const val SIGNED_ROOM = 0.165f
private const val NUMBER_LIFT = 0.012f
private const val GAP = 0.018f
private const val SIGN = 0.13f
private const val SIGN_BESIDE = 0.115f
private const val SIGN_ALONE = 0.17f
private const val SIGN_AMONG = 0.1f

// The filled triangle looks larger than an arrow.
private const val WARNING = 0.115f
private const val DISTANCE = 0.054f
private const val DISTANCE_ROOM = 0.16f

// Wider than the sign over it, as the number.
private const val DISTANCE_LIFT = 0.026f
private const val BESIDE_LIFT = 0.012f
private const val STATE = 0.056f
private const val SIDE_STATE = 0.05f
