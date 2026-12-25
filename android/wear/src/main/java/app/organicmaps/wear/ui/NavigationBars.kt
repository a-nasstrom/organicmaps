package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleStartEffect
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LocalTextStyle
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.GuidanceStep
import app.organicmaps.wear.route.Guide
import app.organicmaps.wear.route.Lap
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Turn
import app.organicmaps.wear.route.WorkoutEvents

/** Above the cards, which a notice must leave their room: in one line. */
internal val LocalNoticeOneLine = staticCompositionLocalOf { false }

/** The notice is seen: not of the map under another screen, which stays composed. */
internal val LocalNoticeSeen = compositionLocalOf { true }

/**
 * What is told beside the panel, in one row under the clock over the map's part, or above the outing's cards: the one
 * the core chooses of all that waits ([PanelNotice]). The next turn is drawn beside it on the map only.
 */
@Composable
internal fun OutingNotice(state: AppState, panel: SidePanel?, isTellingRouteNotRestored: Boolean, modifier: Modifier) {
    val navigator = state.navigator
    val guide = navigator.guide.takeIf { navigator.phase == Navigator.Phase.NAVIGATING }
    val now = guide?.state
    val passing = navigator.guide.passingStep()
    val waiting = state.waitingNotices(isTellingRouteNotRestored, panel, guide, passing)
    val told = PanelNotice.of(waiting, panel?.turn?.takeUnless { LocalNoticeOneLine.current })
    val events = navigator.workout.events
    TellTheCore(told, state)
    when (told) {
        PanelNotice.NONE -> Unit

        PanelNotice.ROUTE_NOT_RESTORED -> RouteNotRestoredPanel(modifier)

        PanelNotice.REROUTING -> ReroutingPanel(state.north, modifier)

        // The turn and the distances are the last position's: not told as current (V-17).
        PanelNotice.POSITION_LOST -> PositionLostPanel(events.waitingMark, modifier)

        PanelNotice.WRONG_WAY -> StepPanel(GuidanceStep.WrongWay, state.north, modifier)

        PanelNotice.OFF_ROUTE ->
            now?.let { StepPanel(GuidanceStep.OffRoute(it.rejoinMeters, it.rejoinCourse), state.north, modifier) }

        PanelNotice.POINT_REACHED ->
            StatusPanel(
                listOf(stringResource(R.string.watch_point_reached)),
                Sign(R.drawable.ic_check),
                palette.goodSurface,
                modifier,
            )

        PanelNotice.LAP, PanelNotice.MARK -> EventPanel(told, events, modifier)

        PanelNotice.ROUTE_START, PanelNotice.STOP_REACHED, PanelNotice.DAYLIGHT, PanelNotice.PLACE_AHEAD ->
            passing?.let { StepPanel(it, state.north, modifier) }
    }
}

// A lap that ended or a mark dropped.
@Composable
private fun EventPanel(told: PanelNotice, events: WorkoutEvents, modifier: Modifier) {
    if (told == PanelNotice.LAP) {
        events.lapNotice?.let { (number, times) -> LapPanel(number, times, modifier) }
    } else {
        events.markNotice?.let { MarkPanel(it, events.waitingMark == it, modifier) }
    }
}

// The core counts by it how long a mark was told: only while it is seen.
@Composable
private fun TellTheCore(told: PanelNotice, state: AppState) {
    val events = state.navigator.workout.events
    val teller = remember { Any() }
    // With the wrist down the cards stay composed under the always-on screen.
    if (!LocalNoticeSeen.current || state.ambient != null) return
    LifecycleStartEffect(told, events.markNotice) {
        events.onNotice(teller, told.ordinal)
        onStopOrDispose { events.onNoticeUnseen(teller) }
    }
}

// All there is to tell; which of it is shown is the core's choice.
private fun AppState.waitingNotices(
    isTellingRouteNotRestored: Boolean,
    panel: SidePanel?,
    guide: Guide?,
    passing: GuidanceStep?,
) = listOfNotNull(
    PanelNotice.ROUTE_NOT_RESTORED.takeIf { isTellingRouteNotRestored },
    PanelNotice.REROUTING.takeIf { guide?.isRerouting == true },
    PanelNotice.POSITION_LOST.takeIf { panel?.isPositionLostTold == true },
    PanelNotice.WRONG_WAY.takeIf { guide?.state?.isWrongWay == true },
    PanelNotice.OFF_ROUTE.takeIf { guide?.state?.isOffRoute == true },
    PanelNotice.POINT_REACHED.takeIf { direction.isReached },
    PanelNotice.LAP.takeIf { navigator.workout.events.lapNotice != null },
    PanelNotice.MARK.takeIf { navigator.workout.events.markNotice != null },
    when (passing) {
        is GuidanceStep.RouteStart -> PanelNotice.ROUTE_START
        is GuidanceStep.StopReached, is GuidanceStep.MarkReached -> PanelNotice.STOP_REACHED
        is GuidanceStep.Daylight -> PanelNotice.DAYLIGHT
        is GuidanceStep.Near -> PanelNotice.PLACE_AHEAD
        else -> null
    },
)

// A state of the guidance instead of the next turn: off the route with an arrow to the point of the route ahead to
// rejoin it at, turning as the compass's north does; the wrong way, a new route, a place ahead.
@Composable
private fun StepPanel(step: GuidanceStep, north: Float, modifier: Modifier) {
    val offRoute = step as? GuidanceStep.OffRoute
    val course = offRoute?.course?.takeIf { it >= 0 }
    // The distance back apart from the running text, never cut (V-45).
    val text = if (offRoute != null) stringResource(R.string.watch_off_route) else step.text(LocalContext.current)
    // The sunset's time is on the route's overview too: left out where only the warning fits.
    val warning = (step as? GuidanceStep.Daylight)?.let { stringResource(it.daylight.light.warning) }
    StatusPanel(
        texts = listOfNotNull(text, warning),
        value = offRoute?.let { PlaceTexts.distance(it.meters) },
        sign =
            Sign(
                icon =
                    when {
                        step == GuidanceStep.Rerouting -> null
                        course != null -> R.drawable.ic_way_arrow
                        else -> step.icon
                    },
                rotation = course?.let { it.toFloat() + north } ?: 0f,
            ).takeIf { warning == null },
        color = panelColor(step),
        modifier = modifier,
    )
}

// Over the cards a sign alone: its words do not fit there in one line, and it is gone before they run by.
@Composable
private fun ReroutingPanel(north: Float, modifier: Modifier) {
    if (!LocalNoticeOneLine.current) return StepPanel(GuidanceStep.Rerouting, north, modifier)
    val text = GuidanceStep.Rerouting.text(LocalContext.current)
    Box(modifier.clearAndSetSemantics { contentDescription = text }, contentAlignment = Alignment.TopCenter) {
        Box(
            Modifier.size(PANEL_HEIGHT).background(palette.warningSurface, CircleShape).keepTouches(),
            contentAlignment = Alignment.Center,
        ) {
            Icon(painterResource(R.drawable.ic_reroute), null, Modifier.size(REROUTING_ICON), palette.noticeText)
        }
    }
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
            QuestionText(
                stringResource(
                    if (guide.isNoMapToRebuild) R.string.watch_no_map_to_rebuild else R.string.watch_could_not_rebuild,
                ),
            )
        },
        edgeButton = {
            AlertDialogDefaults.EdgeButton(onClick = guide::retryRebuild) {
                WrappingText(
                    stringResource(R.string.try_again),
                    LocalTextStyle.current.copy(textAlign = TextAlign.Center),
                )
            }
        },
    )
}

@Composable
private fun panelColor(step: GuidanceStep): Color = when (step.tone) {
    // As on watchOS, of the place's kind.
    GuidanceStep.Tone.PLACE -> (step as? GuidanceStep.Near)?.let { aheadColor(it.point.kind) } ?: palette.noticeSurface

    GuidanceStep.Tone.GOOD -> palette.goodSurface

    GuidanceStep.Tone.NOTICE -> palette.warningSurface

    GuidanceStep.Tone.WARNING -> palette.dangerSurface
}

// A spinner without an icon; in the text's color without its own; turned by degrees.
private class Sign(val icon: Int?, val color: Color? = null, val rotation: Float = 0f)

// A state of the navigation instead of the next turn: the first of its texts that fits, without a sign where the words
// need the room. A tap on it is of the notice, not of the map under it, where it dropped a pin.
@Composable
private fun StatusPanel(texts: List<String>, sign: Sign?, color: Color, modifier: Modifier, value: String? = null) {
    PanelRow(color, if (sign == null) WORDS_MARGIN else PANEL_MARGIN, modifier.keepTouches()) {
        if (sign == null) {
            // The words say its meaning.
        } else if (sign.icon == null) {
            CircularProgressIndicator(modifier = Modifier.size(STATUS_ICON), strokeWidth = 2.dp)
        } else {
            Icon(
                painterResource(sign.icon),
                contentDescription = null,
                tint = sign.color ?: palette.noticeText,
                modifier = Modifier.size(STATUS_ICON).rotate(sign.rotation),
            )
        }
        NoticeText(texts, Modifier.weight(1f))
        value?.let { Text(it, style = MaterialTheme.typography.labelMedium, maxLines = 1, softWrap = false) }
    }
}

// In two lines where one is short, as beside the panel, read at once: whole words, in a smaller size where they need
// it, the next text where that is not enough; running only when none fits.
@Composable
private fun NoticeText(texts: List<String>, modifier: Modifier) {
    val style = MaterialTheme.typography.labelMedium
    val maxLines = if (LocalNoticeOneLine.current) 1 else 2
    val measurer = rememberTextMeasurer()
    BoxWithConstraints(modifier) {
        val width = Constraints(maxWidth = constraints.maxWidth)
        val fitting =
            remember(texts, style, width, maxLines) {
                val sizes = FIT_SCALES.map { style.copy(fontSize = style.fontSize * it) }
                texts.flatMap { text -> sizes.map { text to it } }.firstOrNull { (text, size) ->
                    val measured = measurer.measure(text, size, maxLines = maxLines, constraints = width)
                    // A word wider than the line is broken, which is no overflow.
                    val widestWord = measured.multiParagraph.intrinsics.minIntrinsicWidth
                    !measured.hasVisualOverflow && widestWord <= width.maxWidth
                }
            }
        if (fitting != null) {
            Text(fitting.first, style = fitting.second, maxLines = maxLines)
        } else {
            Marquee(texts.last(), style = style)
        }
    }
}

@Composable
private fun PanelRow(color: Color, margin: Dp, modifier: Modifier, content: @Composable RowScope.() -> Unit) {
    val height = if (LocalNoticeOneLine.current) Modifier.height(ONE_LINE_HEIGHT) else Modifier.heightIn(PANEL_HEIGHT)
    val shape = RoundedCornerShape(PANEL_HEIGHT / 2)
    // The dark one melts into a dark map and into the cards.
    val edge = if (color == palette.noticeSurface) Modifier.border(1.dp, palette.panelEdge, shape) else Modifier
    Row(
        modifier =
            modifier
                .then(height)
                .background(color, shape)
                .then(edge)
                .padding(horizontal = margin, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        content = content,
    )
}

/** The route of a recovered navigation could not be restored: the workout goes on as a recording. */
@Composable
internal fun RouteNotRestoredPanel(modifier: Modifier) {
    val text = stringResource(R.string.watch_route_not_restored)
    StatusPanel(listOf(text), Sign(R.drawable.ic_error), palette.warningSurface, modifier)
}

/** Dark, not of the laps' yellow: Pause is yellow too. */
@Composable
private fun LapPanel(number: Int, lap: Lap, modifier: Modifier) {
    val text = stringResource(R.string.watch_lap) + " $number • " + WorkoutTexts.elapsed(lap.seconds)
    StatusPanel(listOf(text), Sign(R.drawable.ic_lap, palette.pause), palette.noticeSurface, modifier)
}

/** The mark dropped meanwhile waits for the position too. */
@Composable
private fun PositionLostPanel(waitingMark: Int?, modifier: Modifier) = StatusPanel(
    listOf(waitingMark?.let { waitingMarkText(it) } ?: stringResource(R.string.watch_waiting_for_gps)),
    Sign(icon = null).takeIf { waitingMark == null },
    palette.warningSurface,
    modifier,
)

/** A mark dropped, or the one already at this spot. */
@Composable
private fun MarkPanel(number: Int, isWaiting: Boolean, modifier: Modifier) = StatusPanel(
    listOf(if (isWaiting) waitingMarkText(number) else markName(number)),
    Sign(R.drawable.ic_mark, palette.accent).takeIf { !isWaiting },
    palette.noticeSurface,
    modifier,
)

@Composable
private fun waitingMarkText(number: Int): String = stringResource(R.string.watch_mark_waiting_for_gps, number)

@Composable
internal fun markName(number: Int): String = stringResource(R.string.watch_mark) + " $number"

private val PANEL_HEIGHT = 32.dp
private val ONE_LINE_HEIGHT = 28.dp
private val PANEL_MARGIN = 10.dp
private val WORDS_MARGIN = 6.dp
private val STATUS_ICON = 18.dp
private val REROUTING_ICON = 24.dp
