package app.organicmaps.wear.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Workout

/**
 * The navigation or the workout behind the map, as NavigationStatsScreen in the watchOS app, in one list rather than
 * its pages: Pause, the four main fields, the other controls under them, what matters most ahead, the other fields,
 * the heights with the position on them. Closed when the workout ends.
 */
@Composable
internal fun NavigationScreen(state: AppState, onAhead: () -> Unit, onField: (Metric) -> Unit, onMap: () -> Unit) {
    val navigator = state.navigator
    var isAsking by remember { mutableStateOf(false) }
    var isAskingBack by remember { mutableStateOf(false) }
    val isNavigating = navigator.phase == Navigator.Phase.NAVIGATING
    val isRunning = navigator.workout.isRunning
    LaunchedEffect(isRunning) { if (!isRunning) onMap() }
    val fields = state.pages.fields(state.workoutKind, isNavigating)
    ListScreen(navigator.destination?.name?.ifEmpty { null } ?: stringResource(R.string.watch_workout)) {
        // Pause first and largest, on the first screen of the smallest watch (wearable::screen::GetControls); above
        // the fields, so that a press on a field never lands on it, nor on Stop, after the fields and a gap.
        if (isRunning) pauseRow(navigator)
        val links =
            PageLinks(
                onField,
                onAhead,
                onMap,
                onStop = { if (state.settings.stopConfirmation) isAsking = true else navigator.stop() },
                onBack = { isAskingBack = true },
            )
        // The rest in the core's order, as watchOS's pages (wearable::screen::GetPages): what lies ahead right after
        // the first fields, as wanted at a stop.
        pages(state, fields).forEach { pageRows(it, state, fields, links) }
        sensorsRow(state)
    }
    LapNotice(navigator)
    StopDialog(isAsking, navigator.isRecordingOnly, onDismiss = { isAsking = false }) {
        isAsking = false
        navigator.stop()
    }
    val startName = stringResource(R.string.watch_start_point)
    BackDialog(isAskingBack, onDismiss = { isAskingBack = false }) { isSameWay ->
        isAskingBack = false
        onMap()
        navigator.backToStart(isSameWay, startName)
    }
}

// A lap by hand is taken here, away from the map's banner: told here too, under the clock wherever the list is, not in
// a row of it out of sight.
@Composable
private fun LapNotice(navigator: Navigator) {
    val (number, lap) = navigator.workout.events.lapNotice ?: return
    BoxWithConstraints(Modifier.fillMaxSize(), contentAlignment = Alignment.TopCenter) {
        val place = Modifier.padding(top = maxHeight * LAP_TOP_SHARE).width(maxWidth * LAP_WIDTH_SHARE)
        LapPanel(number, lap, place)
    }
}

/** Where the rows of the pages lead. */
private class PageLinks(
    val onField: (Metric) -> Unit,
    val onAhead: () -> Unit,
    val onMap: () -> Unit,
    val onStop: () -> Unit,
    val onBack: () -> Unit,
)

private fun pages(state: AppState, fields: List<Metric>): List<ScreenLists.Page> {
    val navigator = state.navigator
    val samples = navigator.workout.samples
    return ScreenLists.pages(
        hasAhead = hasAhead(state),
        hasMoreFields = fields.size > MAIN_FIELDS,
        hasElevation = navigator.route?.elevation != null || hasAltitude(state),
        hasHeartRate = samples.count { it.heartRate != null } > 1,
    )
}

// The heights done, without a route's.
private fun hasAltitude(state: AppState) =
    state.navigator.route == null && state.navigator.workout.samples.count { it.altitude != null } > 1

private fun ListRows.pageRows(page: ScreenLists.Page, state: AppState, fields: List<Metric>, links: PageLinks) {
    when (page) {
        // Under the first fields, once, how to change them, as on watchOS.
        ScreenLists.Page.FIELDS -> {
            plain { MetricTiles(state, fields.take(MAIN_FIELDS), links.onField) }
            plain { MetricsHint() }
            plain { Spacer(Modifier.height(CONTROLS_GAP)) }
        }

        ScreenLists.Page.AHEAD -> aheadPart(state, links.onAhead, links.onMap)

        ScreenLists.Page.CONTROLS -> controlRows(state.navigator, links.onStop, links.onBack)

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

@Composable
private fun PauseStatus(pause: Workout.WorkoutPause, isProvisional: Boolean) {
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Icon(painterResource(R.drawable.ic_pause), contentDescription = null, tint = PAUSE_YELLOW)
        // The first seconds of a lost signal read as on the bars, not as a pause (S7, review 9).
        Marquee(
            stringResource(
                when {
                    isProvisional -> R.string.watch_waiting_for_gps
                    pause == Workout.WorkoutPause.BY_USER -> R.string.watch_paused
                    else -> R.string.watch_auto_pause
                },
            ),
            style = MaterialTheme.typography.labelMedium,
            color = PAUSE_YELLOW,
        )
    }
}

// The user's pause until the user goes on; Pause also over the automatic one, which then waits for the user. On the
// approach to a route's start it waits too: no workout counts yet, as on watchOS.
private fun ListRows.pauseRow(navigator: Navigator) {
    val isPausedByUser = navigator.workout.pause == Workout.WorkoutPause.BY_USER
    val color = if (isPausedByUser) AHEAD_GREEN else PAUSE_YELLOW
    row { modifier, transformation ->
        Button(
            onClick = { navigator.setPausedByUser(!isPausedByUser) },
            modifier = modifier.height(PAUSE_HEIGHT),
            enabled = !navigator.workout.waitsForRoute,
            transformation = transformation,
            icon = {
                Icon(
                    painterResource(if (isPausedByUser) R.drawable.ic_play else R.drawable.ic_pause),
                    contentDescription = null,
                )
            },
            label = { Marquee(stringResource(if (isPausedByUser) R.string.continue_button else R.string.watch_pause)) },
            colors =
                ButtonDefaults.buttonColors(
                    containerColor = color,
                    contentColor = Color.Black,
                    iconColor = Color.Black,
                ),
        )
    }
}

private fun ListRows.stopRow(onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_close), contentDescription = null) },
            label = { Marquee(stringResource(R.string.navigation_stop_button)) },
            colors = ButtonDefaults.filledTonalButtonColors(contentColor = STOP_RED, iconColor = STOP_RED),
        )
    }
}

private fun ListRows.lapRow(navigator: Navigator) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = navigator.workout::markLap,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_lap), contentDescription = null) },
            label = { Marquee(stringResource(R.string.watch_lap)) },
            colors = ButtonDefaults.filledTonalButtonColors(iconColor = Metric.Tone.TIME.color),
        )
    }
}

// The heart rate so far; drawn anew when a sample comes.
private fun ListRows.heartRateChart(state: AppState) {
    val workout = state.navigator.workout
    plain {
        val readings = workout.readings
        HeartRateChart(workout.samples, readings.averageHeartRate, readings.maxHeartRate, state.settings.maxHeartRate)
    }
}

// The controls after Pause in the core's order (wearable::screen::GetControls), and why the workout stands under them,
// as on watchOS: above them it would move them under the finger.
private fun ListRows.controlRows(navigator: Navigator, onStop: () -> Unit, onBack: () -> Unit) {
    ScreenLists.controls(navigator.workout.events.countsLaps, navigator.canGoBackToStart).forEach { control ->
        when (control) {
            ScreenLists.Control.PAUSE -> Unit
            ScreenLists.Control.LAP -> lapRow(navigator)
            ScreenLists.Control.STOP -> stopRow(onStop)
            ScreenLists.Control.BACK_TO_START -> backToStartRow(onBack)
        }
    }
    navigator.workout.pause?.let { pause -> plain { PauseStatus(pause, navigator.workout.isPauseProvisional) } }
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
            label = { Marquee(stringResource(R.string.watch_health_access_title)) },
            colors = ButtonDefaults.filledTonalButtonColors(iconColor = STOP_RED),
        )
    }
}

private fun ListRows.backToStartRow(onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_back_to_start), contentDescription = null) },
            label = { Marquee(stringResource(R.string.watch_back_to_start)) },
            colors = ButtonDefaults.filledTonalButtonColors(iconColor = AHEAD_GREEN),
        )
    }
}

// The same way back or the shortest one, as the Compass app's Backtrack on watchOS.
@Composable
private fun BackDialog(visible: Boolean, onDismiss: () -> Unit, onBack: (isSameWay: Boolean) -> Unit) {
    AlertDialog(
        visible = visible,
        onDismissRequest = onDismiss,
        title = { Marquee(stringResource(R.string.watch_back_to_start)) },
    ) {
        for ((label, isSameWay) in listOf(
            R.string.watch_back_same_way to true,
            R.string.watch_back_by_route to false,
        )) {
            item {
                FilledTonalButton(
                    onClick = { onBack(isSameWay) },
                    modifier = Modifier.fillMaxWidth(),
                    label = { Marquee(stringResource(label)) },
                )
            }
        }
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
            Marquee(stringResource(R.string.watch_ahead) + "  ›", color = AHEAD_GREEN)
        }
    }
    highlights.forEach { aheadRow(state, it, onMap) }
}

private const val LAP_TOP_SHARE = 0.125f
private const val LAP_WIDTH_SHARE = 0.7f
private const val HINT_WIDTH_SHARE = 0.85f
private val PAUSE_HEIGHT = 60.dp

// Between the fields and the first control under them.
private val CONTROLS_GAP = 12.dp

// At a glance on the first screen, as the first page of the watchOS app.
private const val MAIN_FIELDS = 4
internal val STOP_RED = Color(0xFFFF453A)
private val AHEAD_GREEN = Color(0xFF30D158)
private val PAUSE_YELLOW = Color(0xFFFFD60A)
