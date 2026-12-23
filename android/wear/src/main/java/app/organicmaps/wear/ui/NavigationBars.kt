package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.GuidanceStep
import app.organicmaps.wear.route.Lap
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Turn
import kotlin.math.roundToInt

/**
 * What to do now, in one thin row under the clock, as the top of the watchOS app's map while navigating: the route
 * being built again, its start, a stop or the sunset told for a few seconds, the wrong way, the way back to the
 * route, else the next turn.
 */
@Composable
internal fun GuidancePanel(state: AppState, modifier: Modifier = Modifier) {
    // The turn and its distance are the last position's: not told as current (V-17). A new route is still told.
    val step = state.navigator.guide.step()
    if (state.navigator.workout.isPositionLost && step != null && step != GuidanceStep.Rerouting) {
        StatusPanel(stringResource(R.string.watch_waiting_for_gps), Sign(icon = null), palette.warningSurface, modifier)
        return
    }
    when (step) {
        null -> Unit

        // Far from the turn its sign is enough (TurnSign).
        is GuidanceStep.NextTurn -> if (state.navigator.guide.isTurnClose) TurnPanel(step.state, modifier)

        else -> StepPanel(step, state.north, modifier)
    }
}

// A state of the guidance instead of the next turn: off the route with an arrow to the point of the route ahead to
// rejoin it at, turning as the compass's north does; the wrong way, a new route, a place ahead.
@Composable
private fun StepPanel(step: GuidanceStep, north: Float, modifier: Modifier) {
    val offRoute = step as? GuidanceStep.OffRoute
    val course = offRoute?.course?.takeIf { it >= 0 }
    // The distance back apart from the running text, never cut (V-45).
    val text = if (offRoute != null) stringResource(R.string.watch_off_route) else step.text(LocalContext.current)
    StatusPanel(
        text = text,
        value = offRoute?.let { PlaceTexts.distance(it.meters) },
        sign =
            Sign(
                icon =
                    when {
                        step == GuidanceStep.Rerouting -> null
                        course != null -> R.drawable.ic_way_arrow
                        else -> step.icon
                    },
                color = (step as? GuidanceStep.Near)?.let { aheadColor(it.point.kind) } ?: palette.noticeText,
                rotation = course?.let { it.toFloat() + north } ?: 0f,
            ),
        color = panelColor(step.tone),
        modifier = modifier,
    )
}

/**
 * The rebuilds gave up for now (wearable::RouteRebuild): told once, as on watchOS, with Try Again; the watch still
 * tries as the user moves on. A new give-up, after a route was found again or Try Again, is told again.
 */
@Composable
internal fun RebuildFailureDialog(navigator: Navigator) {
    val guide = navigator.guide
    var isTold by rememberSaveable { mutableStateOf(false) }
    LaunchedEffect(guide.couldNotRebuild) { if (!guide.couldNotRebuild) isTold = false }
    AlertDialog(
        visible = guide.couldNotRebuild && !isTold,
        onDismissRequest = { isTold = true },
        title = {
            Text(
                stringResource(
                    if (guide.isNoMapToRebuild) R.string.watch_no_map_to_rebuild else R.string.watch_could_not_rebuild,
                ),
                style = MaterialTheme.typography.bodyMedium,
                textAlign = TextAlign.Center,
                maxLines = Int.MAX_VALUE,
            )
        },
        edgeButton = {
            AlertDialogDefaults.EdgeButton(onClick = guide::retryRebuild) {
                Text(stringResource(R.string.try_again))
            }
        },
    )
}

@Composable
private fun panelColor(tone: GuidanceStep.Tone): Color = when (tone) {
    GuidanceStep.Tone.PLACE -> palette.noticeSurface.copy(alpha = PLACE_ALPHA)
    GuidanceStep.Tone.TURN -> palette.turnSurface
    GuidanceStep.Tone.GOOD -> palette.goodSurface
    GuidanceStep.Tone.NOTICE -> palette.warningSurface
    GuidanceStep.Tone.WARNING -> palette.dangerSurface
}

/**
 * The next turn while it is far: its sign and distance in a small pill between the buttons, under the clock, so that
 * the map is seen; nothing once the panel tells it in full, or something else.
 */
@Composable
internal fun TurnSign(state: AppState, modifier: Modifier = Modifier) {
    val guide = state.navigator.guide
    if (state.navigator.workout.isPositionLost) return
    val turn = (guide.step() as? GuidanceStep.NextTurn)?.state ?: return
    TurnSign(turn, guide.isTurnClose, modifier)
}

/** The sign of a turn that is not close yet; the phone's too. */
@Composable
internal fun TurnSign(turn: NavigationState, isClose: Boolean, modifier: Modifier = Modifier) {
    if (isClose) return
    Row(
        modifier =
            modifier
                .height(SIGN_HEIGHT)
                .background(palette.turnSurface, RoundedCornerShape(SIGN_HEIGHT / 2))
                .padding(horizontal = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Icon(painterResource(turn.turn.icon), contentDescription = null, modifier = Modifier.size(SIGN_ICON))
        Text(
            PlaceTexts.distance(turn.metersToTurn),
            style = MaterialTheme.typography.labelMedium,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
        )
    }
}

/** The turn, its distance, the street running in the rest of the line, the turn after it small at the end. */
@Composable
internal fun TurnPanel(now: NavigationState, modifier: Modifier) {
    PanelRow(palette.turnSurface, modifier) {
        Box {
            Icon(painterResource(now.turn.icon), contentDescription = null, modifier = Modifier.size(TURN_ICON))
            if (now.roundaboutExit > 0) {
                Text(
                    now.roundaboutExit.toString(),
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier.align(Alignment.BottomEnd).offset(x = 4.dp, y = 4.dp),
                )
            }
        }
        Text(
            PlaceTexts.distance(now.metersToTurn),
            style = MaterialTheme.typography.titleMedium,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
        )
        Text(
            now.nextStreet,
            style = MaterialTheme.typography.bodySmall,
            maxLines = 1,
            modifier = Modifier.weight(1f).marquee(),
        )
        if (now.thenTurn != Turn.NONE) {
            Icon(painterResource(now.thenTurn.icon), contentDescription = null, modifier = Modifier.size(THEN_ICON))
        }
    }
}

// A spinner without an icon; in the text's color without its own; turned by degrees.
private class Sign(val icon: Int?, val color: Color? = null, val rotation: Float = 0f)

// A state of the navigation instead of the next turn. A tap on it is of the notice, not of the map under it, where it
// dropped a pin; the turn's sign and panel let the touches through.
@Composable
private fun StatusPanel(text: String, sign: Sign, color: Color, modifier: Modifier, value: String? = null) {
    PanelRow(color, modifier.keepTouches()) {
        if (sign.icon == null) {
            CircularProgressIndicator(modifier = Modifier.size(STATUS_ICON), strokeWidth = 2.dp)
        } else {
            Icon(
                painterResource(sign.icon),
                contentDescription = null,
                tint = sign.color ?: palette.noticeText,
                modifier = Modifier.size(STATUS_ICON).rotate(sign.rotation),
            )
        }
        Text(
            text,
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
            modifier = Modifier.weight(1f).marquee(),
        )
        value?.let { Text(it, style = MaterialTheme.typography.labelMedium, maxLines = 1, softWrap = false) }
    }
}

@Composable
private fun PanelRow(color: Color, modifier: Modifier, content: @Composable RowScope.() -> Unit) {
    Row(
        modifier =
            modifier
                .height(PANEL_HEIGHT)
                .background(color, RoundedCornerShape(PANEL_HEIGHT / 2))
                .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        content = content,
    )
}

/**
 * What is left at the very bottom of the map, as RemainingView in the watchOS app, made for the round screen: a lens
 * along its edge, clear of the position over it, with the distance and the climbing left (to the route's start on the
 * approach) and the way done as an arc along the rim. A tap opens the rest and the controls.
 */
@Composable
internal fun RemainingBar(navigator: Navigator, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val now = navigator.guide.state ?: return
    val ascent = navigator.route?.elevation?.takeIf { !now.isOnApproach }?.ascentLeft(now.routeMetersLeft)
    // As the watchOS bar and the workout's: the heart rate when the sensors give it.
    val heartRate = navigator.workout.readings.heartRate?.let { "♥ ${it.roundToInt()}" }
    val done = palette.progressDone
    val left = palette.progressLeft
    BottomLens(
        onOpen,
        modifier.drawWithContent {
            drawContent()
            drawProgress(now.completion.toFloat().coerceIn(0f, 1f), done, left)
        },
        below = heartRate,
        isMain = true,
    ) {
        if (now.isOnApproach) {
            Text(
                stringResource(R.string.watch_to_start),
                style = MaterialTheme.typography.bodyExtraSmall,
                color = palette.good,
                maxLines = 1,
                modifier = Modifier.weight(1f, fill = false).marquee(),
            )
        }
        StopSign(navigator.workout)
        LensDistance(now.metersLeft, ascent, isCurrent = !navigator.workout.isPositionLost)
    }
}

/** A lap just ended, with its number and moving time; not over a turn that is close nor what is wrong. */
internal val AppState.shownLap: Pair<Int, Lap>?
    get() {
        val step = if (navigator.phase == Navigator.Phase.NAVIGATING) navigator.guide.step() else null
        val isFree = step == null || (step is GuidanceStep.NextTurn && !navigator.guide.isTurnClose)
        return navigator.workout.events.lapNotice.takeIf { isFree }
    }

/** The route of a recovered navigation could not be restored: the workout goes on as a recording. */
@Composable
internal fun RouteNotRestoredPanel(modifier: Modifier) {
    val text = stringResource(R.string.watch_route_not_restored)
    StatusPanel(text, Sign(R.drawable.ic_error), palette.warningSurface, modifier)
}

/** Dark, not of the laps' yellow: it also lies over the controls, some of them yellow. */
@Composable
internal fun LapPanel(number: Int, lap: Lap, modifier: Modifier) {
    val text = stringResource(R.string.watch_lap) + " $number • " + WorkoutTexts.elapsed(lap.seconds)
    StatusPanel(text, Sign(R.drawable.ic_lap, palette.pause), palette.noticeSurface, modifier)
}

// The way done along the rim, from the left to the right.
private fun DrawScope.drawProgress(share: Float, done: Color, left: Color) {
    val inset = ARC_INSET.toPx()
    val side = size.width - inset * 2
    val topLeft = Offset(inset, size.height - size.width + inset)
    val stroke = Stroke(ARC_WIDTH.toPx(), cap = StrokeCap.Round)
    val start = BOTTOM_ANGLE + ARC_SWEEP / 2
    drawArc(left, start, -ARC_SWEEP, false, topLeft, Size(side, side), style = stroke)
    if (share > 0) drawArc(done, start, -ARC_SWEEP * share, false, topLeft, Size(side, side), style = stroke)
}

private val PANEL_HEIGHT = 32.dp
private val SIGN_HEIGHT = 26.dp
private val SIGN_ICON = 18.dp
private val TURN_ICON = 22.dp
private val THEN_ICON = 16.dp
private val STATUS_ICON = 18.dp

private const val BOTTOM_ANGLE = 90f
private const val ARC_SWEEP = 80f
private val ARC_INSET = 6.dp
private val ARC_WIDTH = 4.dp

// The panel of a place ahead lets the map through a little.
private const val PLACE_ALPHA = 0.9f
