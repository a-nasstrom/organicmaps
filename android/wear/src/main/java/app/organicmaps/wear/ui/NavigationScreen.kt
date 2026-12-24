package app.organicmaps.wear.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.BackChoice
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator

/**
 * The navigation or the workout behind the map, as NavigationStatsScreen in the watchOS app, in one list rather than
 * its pages: the cards of its controls, the four main fields, what matters most ahead, the other fields, the heights
 * with the position on them; the settings last, the one thing of the rest of the app here: its menu waits for the
 * end. Closed when the workout ends.
 */
@Composable
internal fun NavigationScreen(
    state: AppState,
    onAhead: () -> Unit,
    onField: (Metric) -> Unit,
    onSettings: () -> Unit,
    onMap: () -> Unit,
) {
    val navigator = state.navigator
    var isAsking by remember { mutableStateOf(false) }
    var waysBack by remember { mutableStateOf(emptyList<BackChoice>()) }
    val isNavigating = navigator.phase == Navigator.Phase.NAVIGATING
    val isRunning = navigator.workout.isRunning
    LaunchedEffect(isRunning) { if (!isRunning) onMap() }
    val fields = state.pages.fields(state.workoutKind, isNavigating)
    val startName = stringResource(R.string.watch_start_point)
    val markTitle = stringResource(R.string.watch_mark)
    val goBack = { choice: BackChoice ->
        onMap()
        navigator.goBack(choice, if (choice.mark == 0) startName else "$markTitle ${choice.mark}")
    }
    val title = navigator.destination?.name?.ifEmpty { null } ?: stringResource(R.string.watch_workout)
    // The sign of a route planned again is narrower than the title it is told over (CardsNotice).
    ListScreen(if (navigator.guide.isRerouting) "" else title) {
        val links =
            PageLinks(
                onField,
                onAhead,
                onMap,
                onStop = { if (state.settings.stopConfirmation) isAsking = true else navigator.stop() },
                // One way is gone at once; of more, one question.
                onBack = { choices -> choices.singleOrNull()?.let(goBack) ?: run { waysBack = choices } },
            )
        // The core's order, as watchOS's pages (wearable::screen::GetPages): the cards first, what lies ahead right
        // after the first fields, as wanted at a stop.
        pages(state, fields).forEach { pageRows(it, state, fields, links) }
        sensorsRow(state)
        settingsRow(onSettings)
    }
    CardsNotice(state)
    StopDialog(isAsking, navigator.isRecordingOnly, onDismiss = { isAsking = false }) {
        isAsking = false
        navigator.stop()
    }
    BackDialog(waysBack, onDismiss = { waysBack = emptyList() }) { choice ->
        waysBack = emptyList()
        goBack(choice)
    }
}

// What the map tells beside its panel is told over the cards too: off the route, a lap and a mark by hand. In one line
// in the title's place, under the clock wherever the list is, not in a row of it out of sight.
@Composable
private fun CardsNotice(state: AppState) {
    val panel = SidePanel.of(state.sidePanelInput(LocalConfiguration.current.isScreenRound))
    BoxWithConstraints(Modifier.fillMaxSize(), contentAlignment = Alignment.TopCenter) {
        val place = Modifier.padding(top = maxHeight * NOTICE_TOP_SHARE).width(maxWidth * NOTICE_WIDTH_SHARE)
        CompositionLocalProvider(LocalNoticeOneLine provides true) {
            OutingNotice(state, panel, isTellingRouteNotRestored = false, place)
        }
    }
}

/** Where the rows of the pages lead. */
private class PageLinks(
    val onField: (Metric) -> Unit,
    val onAhead: () -> Unit,
    val onMap: () -> Unit,
    val onStop: () -> Unit,
    val onBack: (List<BackChoice>) -> Unit,
)

private fun pages(state: AppState, fields: List<Metric>): List<ScreenLists.Page> {
    val navigator = state.navigator
    val samples = navigator.workout.samples
    return ScreenLists.pages(
        hasAhead = hasAhead(state),
        hasMoreFields = fields.size > MAIN_FIELDS,
        hasRouteHeights = navigator.route?.elevation != null,
        heights = samples.count { it.altitude != null },
        heartRates = samples.count { it.heartRate != null },
    )
}

private fun ListRows.pageRows(page: ScreenLists.Page, state: AppState, fields: List<Metric>, links: PageLinks) {
    when (page) {
        // Under the first fields, once, how to change them, as on watchOS.
        ScreenLists.Page.FIELDS -> {
            plain { MetricTiles(state, fields.take(MAIN_FIELDS), links.onField) }
            plain { MetricsHint() }
        }

        ScreenLists.Page.AHEAD -> aheadPart(state, links.onAhead, links.onMap)

        ScreenLists.Page.CONTROLS -> plain { OutingCards(state, links.onStop, links.onBack) }

        ScreenLists.Page.MORE_FIELDS -> plain { MetricTiles(state, fields.drop(MAIN_FIELDS), links.onField) }

        ScreenLists.Page.ELEVATION -> elevationChart(state)

        ScreenLists.Page.HEART_RATE -> heartRateChart(state)
    }
}

@Composable
private fun MetricsHint() {
    Text(
        stringResource(R.string.watch_metrics_hint),
        modifier = Modifier.fillMaxWidth(HINT_WIDTH_SHARE),
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        textAlign = TextAlign.Center,
    )
}

// The route's heights with the position on them, else the heights done.
private fun ListRows.elevationChart(state: AppState) {
    val navigator = state.navigator
    val elevation = navigator.route?.elevation
    plain {
        if (elevation != null) {
            val left = navigator.guide.state?.takeIf { !it.isOnApproach }?.routeMetersLeft
            ElevationChart(elevation, navigator.type, passedMeters = left?.let { elevation.length - it })
        } else {
            AltitudeChart(navigator.workout.samples)
        }
    }
}

@Composable
internal fun StopDialog(visible: Boolean, isRecording: Boolean, onDismiss: () -> Unit, onStop: () -> Unit) {
    val title = if (isRecording) R.string.watch_stop_recording_question else R.string.watch_stop_navigation_question
    AlertDialog(
        visible = visible,
        onDismissRequest = onDismiss,
        title = { Marquee(stringResource(title), style = MaterialTheme.typography.titleSmall) },
        confirmButton = { AlertDialogDefaults.ConfirmButton(onClick = onStop) },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = onDismiss) },
    )
}

// The heart rate so far; drawn anew when a sample comes.
private fun ListRows.heartRateChart(state: AppState) {
    val workout = state.navigator.workout
    plain {
        val readings = workout.readings
        HeartRateChart(workout.samples, readings.averageHeartRate, readings.maxHeartRate, state.settings.maxHeartRate)
    }
}

// Not measured for want of access: asked for again.
private fun ListRows.sensorsRow(state: AppState) {
    if (!state.lacksSensors) return
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = { state.askSensors?.invoke() },
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_heart_filled), contentDescription = null) },
            label = { RowLabel(stringResource(R.string.watch_health_access_title)) },
            colors = ButtonDefaults.filledTonalButtonColors(iconColor = palette.heart),
        )
    }
}

private fun ListRows.settingsRow(onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_settings), contentDescription = null) },
            label = { RowLabel(stringResource(R.string.settings)) },
        )
    }
}

private fun hasAhead(state: AppState): Boolean {
    val guide = state.navigator.guide
    return guide.ahead.highlights(guide.passedMeters ?: 0.0).isNotEmpty()
}

// What matters most on the way; the title opens it all.
private fun ListRows.aheadPart(state: AppState, onAhead: () -> Unit, onMap: () -> Unit) {
    val guide = state.navigator.guide
    val highlights = guide.ahead.highlights(guide.passedMeters ?: 0.0)
    if (highlights.isEmpty()) return
    row { modifier, transformation ->
        ListSubHeader(
            modifier = modifier.clickable(role = Role.Button, onClick = onAhead),
            transformation = transformation,
        ) {
            Marquee(stringResource(R.string.watch_ahead) + "  ›", color = palette.good)
        }
    }
    highlights.forEach { aheadRow(state, it, onMap) }
}

private const val NOTICE_TOP_SHARE = 0.125f
private const val NOTICE_WIDTH_SHARE = 0.7f
private const val HINT_WIDTH_SHARE = 0.85f

// At a glance on the first screen, as the first page of the watchOS app.
private const val MAIN_FIELDS = 4
