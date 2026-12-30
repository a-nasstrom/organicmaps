package app.organicmaps.wear.ui

import android.view.View
import androidx.compose.foundation.layout.Box
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.unit.LayoutDirection
import androidx.lifecycle.compose.LifecycleStartEffect
import app.organicmaps.wear.R
import app.organicmaps.wear.route.AheadKind
import app.organicmaps.wear.route.GuidanceStep
import app.organicmaps.wear.route.Guide
import app.organicmaps.wear.route.Lap
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.WorkoutEvents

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
    val isStopAsked = navigator.guide.missedStop.asked != null
    val told = PanelNotice.of(waiting, panel?.turn?.takeUnless { LocalNoticeOneLine.current }, isStopAsked)
    TellTheCore(told, state)
    Box(modifier, contentAlignment = Alignment.TopCenter) {
        CompositionLocalProvider(LocalLayoutDirection provides languageDirection()) {
            NoticePlate(told, state, now, passing)
        }
    }
}

// The app is laid out from left to right in every language, a notice is a sentence.
@Composable
private fun languageDirection(): LayoutDirection {
    val isRtl = LocalConfiguration.current.layoutDirection == View.LAYOUT_DIRECTION_RTL
    return if (isRtl) LayoutDirection.Rtl else LayoutDirection.Ltr
}

@Composable
private fun NoticePlate(told: PanelNotice, state: AppState, now: NavigationState?, passing: GuidanceStep?) {
    val events = state.navigator.workout.events
    when (told) {
        PanelNotice.NONE -> Unit

        PanelNotice.ROUTE_NOT_RESTORED -> RouteNotRestoredPanel()

        PanelNotice.REROUTING -> ReroutingPanel(state.north)

        // The turn and the distances are the last position's: not told as current (V-17).
        PanelNotice.POSITION_LOST -> PositionLostPanel(events.waitingMark)

        PanelNotice.WRONG_WAY -> StepPanel(GuidanceStep.WrongWay, state.north)

        PanelNotice.OFF_ROUTE ->
            now?.let { StepPanel(GuidanceStep.OffRoute(it.rejoinMeters, it.rejoinCourse), state.north) }

        PanelNotice.POINT_REACHED ->
            StatusPanel(
                listOf(stringResource(R.string.watch_point_reached)),
                Sign(R.drawable.ic_check),
                palette.goodSurface,
            )

        PanelNotice.ON_TRAIL ->
            StatusPanel(
                listOf(stringResource(R.string.watch_on_trail)),
                Sign(R.drawable.ic_check),
                palette.goodSurface,
            )

        PanelNotice.LAP, PanelNotice.MARK -> EventPanel(told, events)

        PanelNotice.ROUTE_START, PanelNotice.STOP_REACHED, PanelNotice.DAYLIGHT, PanelNotice.PLACE_AHEAD ->
            passing?.let { StepPanel(it, state.north) }
    }
}

// A lap that ended or a mark dropped.
@Composable
private fun EventPanel(told: PanelNotice, events: WorkoutEvents) {
    if (told == PanelNotice.LAP) {
        events.lapNotice?.let { (number, times) -> LapPanel(number, times) }
    } else {
        events.markNotice?.let { MarkPanel(it, events.waitingMark == it) }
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
    PanelNotice.ON_TRAIL.takeIf { navigator.trailGoal.isToldOnTrail },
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
private fun StepPanel(step: GuidanceStep, north: Float) {
    val offRoute = step as? GuidanceStep.OffRoute
    val course = offRoute?.course?.takeIf { it >= 0 }
    // The distance back apart from the running text, never cut (V-45).
    val text = if (offRoute != null) stringResource(R.string.watch_off_route) else step.text(LocalContext.current)
    // The sunset's time is on the route's overview too: left out where only the warning fits.
    val warning = (step as? GuidanceStep.Daylight)?.let { stringResource(it.daylight.light.warning) }
    StatusPanel(
        texts = listOfNotNull(text, warning),
        value = offRoute?.let { NoticeValue(PlaceTexts.distance(it.meters), WIDEST_METERS.map(PlaceTexts::distance)) },
        sign =
            Sign(
                icon =
                    when {
                        step == GuidanceStep.Rerouting -> null
                        course != null -> R.drawable.ic_way_arrow
                        else -> step.icon
                    },
                rotation = course?.let { it.toFloat() + north } ?: 0f,
                mapIcon = step.mapIcon,
            ).takeIf { warning == null },
        color = panelColor(step),
    )
}

// Over the cards a sign alone: its words do not fit there in one line, and it is gone before they run by.
@Composable
private fun ReroutingPanel(north: Float) {
    if (!LocalNoticeOneLine.current) return StepPanel(GuidanceStep.Rerouting, north)
    val text = GuidanceStep.Rerouting.text(LocalContext.current)
    val said = Modifier.clearAndSetSemantics { contentDescription = text }
    SignPanel(Sign(R.drawable.ic_reroute), palette.warningSurface, said)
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
    val reason = if (guide.isNoMapToRebuild) R.string.watch_no_map_to_rebuild else R.string.watch_could_not_rebuild
    AnswerDialog(
        reason.takeIf { guide.couldNotRebuild && !isTold },
        question = { QuestionText(stringResource(it)) },
        onDismiss = { isTold = true },
        answer = { MainAnswer(R.string.downloader_retry, guide::retryRebuild) },
    )
}

@Composable
private fun panelColor(step: GuidanceStep): Color = when (step.tone) {
    // As on watchOS, of the place's kind.
    GuidanceStep.Tone.PLACE ->
        when (val kind = (step as? GuidanceStep.Near)?.point?.kind) {
            null -> palette.noticeSurface
            AheadKind.WATER -> palette.waterSurface
            else -> aheadColor(kind)
        }

    GuidanceStep.Tone.GOOD -> palette.goodSurface

    GuidanceStep.Tone.NOTICE -> palette.warningSurface

    GuidanceStep.Tone.WARNING -> palette.dangerSurface
}

/** The route of a recovered navigation could not be restored: the workout goes on as a recording. */
@Composable
private fun RouteNotRestoredPanel() {
    val text = stringResource(R.string.watch_route_not_restored)
    StatusPanel(listOf(text), Sign(R.drawable.ic_error), palette.warningSurface)
}

/** Dark, not of the laps' yellow: Pause is yellow too. */
@Composable
private fun LapPanel(number: Int, lap: Lap) {
    val text = stringResource(R.string.watch_lap) + "\u00A0$number"
    val time = NoticeValue(WorkoutTexts.elapsed(lap.seconds))
    StatusPanel(listOf(text), Sign(R.drawable.ic_lap, palette.pause), palette.noticeSurface, time)
}

/** The mark dropped meanwhile waits for the position too. */
@Composable
private fun PositionLostPanel(waitingMark: Int?) = StatusPanel(
    listOf(waitingMark?.let { waitingMarkText(it) } ?: stringResource(R.string.watch_waiting_for_gps)),
    Sign(icon = null).takeIf { waitingMark == null },
    palette.warningSurface,
)

/** A mark dropped, or the one already at this spot. */
@Composable
private fun MarkPanel(number: Int, isWaiting: Boolean) = StatusPanel(
    listOf(if (isWaiting) waitingMarkText(number) else markName(number)),
    Sign(R.drawable.ic_mark, palette.accent).takeIf { !isWaiting },
    palette.noticeSurface,
)

@Composable
private fun waitingMarkText(number: Int): String = stringResource(R.string.watch_mark_waiting_for_gps, number)

@Composable
internal fun markName(number: Int): String = stringResource(R.string.watch_mark) + "\u00A0$number"

// Of a distance to the route in each unit it is told in, its digits all of one width.
private val WIDEST_METERS = listOf(250.0, 8800.0)
