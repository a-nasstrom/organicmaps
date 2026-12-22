package app.organicmaps.wear.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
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
        // The controls in the core's order, as on watchOS (wearable::screen::GetControls): Pause first and largest,
        // used at every stop, on the first screen of the smallest watch; above the fields, so that a press on a field
        // never lands on it, nor on Stop, which comes after the fields and a gap.
        val controls = ScreenLists.controls(navigator.workout.events.countsLaps, navigator.canGoBackToStart)
        if (isRunning) pauseRow(navigator)
        plain { MetricTiles(state, fields.take(MAIN_FIELDS), onField) }
        plain { Spacer(Modifier.height(CONTROLS_GAP)) }
        controls.forEach { control ->
            when (control) {
                ScreenLists.Control.PAUSE -> Unit

                ScreenLists.Control.LAP -> lapRow(navigator)

                ScreenLists.Control.STOP ->
                    stopRow { if (state.settings.stopConfirmation) isAsking = true else navigator.stop() }

                ScreenLists.Control.BACK_TO_START -> backToStartRow { isAskingBack = true }
            }
        }
        // Why the workout stands, under its controls as on watchOS: above them it would move them under the finger.
        navigator.workout.pause?.let { pause -> plain { PauseStatus(pause) } }
        aheadPart(state, onAhead, onMap)
        if (fields.size > MAIN_FIELDS) plain { MetricTiles(state, fields.drop(MAIN_FIELDS), onField) }
        navigator.route?.elevation?.let { elevation ->
            plain {
                val left = navigator.guide.state?.takeIf { !it.isOnApproach }?.routeMetersLeft
                ElevationChart(elevation, navigator.type, passedMeters = left?.let { elevation.length - it })
            }
        }
        liveCharts(state)
        sensorsRow(state)
        plain {
            Text(
                stringResource(R.string.watch_metrics_hint),
                modifier = Modifier.fillMaxWidth(HINT_WIDTH_SHARE),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center,
            )
        }
    }
    StopDialog(isAsking, isNavigating, onDismiss = { isAsking = false }) {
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

@Composable
internal fun StopDialog(visible: Boolean, isNavigating: Boolean, onDismiss: () -> Unit, onStop: () -> Unit) {
    val title = if (isNavigating) R.string.watch_stop_navigation_question else R.string.watch_stop_recording_question
    AlertDialog(
        visible = visible,
        onDismissRequest = onDismiss,
        title = { Marquee(stringResource(title), style = MaterialTheme.typography.titleSmall) },
        confirmButton = { AlertDialogDefaults.ConfirmButton(onClick = onStop) },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = onDismiss) },
    )
}

@Composable
private fun PauseStatus(pause: Workout.WorkoutPause) {
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Icon(painterResource(R.drawable.ic_pause), contentDescription = null, tint = PAUSE_YELLOW)
        Marquee(
            stringResource(
                if (pause == Workout.WorkoutPause.BY_USER) R.string.watch_paused else R.string.watch_auto_pause,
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

// The heights done without a route's, and the heart rate so far; drawn anew when a sample comes.
private fun ListRows.liveCharts(state: AppState) {
    val workout = state.navigator.workout
    val samples = workout.samples
    if (state.navigator.route == null && samples.count { it.altitude != null } > 1) plain { AltitudeChart(samples) }
    if (samples.count { it.heartRate != null } > 1) {
        plain {
            val readings = workout.readings
            HeartRateChart(samples, readings.averageHeartRate, readings.maxHeartRate, state.settings.maxHeartRate)
        }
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

private const val HINT_WIDTH_SHARE = 0.85f
private val PAUSE_HEIGHT = 60.dp

// Between the fields and the first control under them.
private val CONTROLS_GAP = 12.dp

// At a glance on the first screen, as the first page of the watchOS app.
private const val MAIN_FIELDS = 4
internal val STOP_RED = Color(0xFFFF453A)
private val AHEAD_GREEN = Color(0xFF30D158)
private val PAUSE_YELLOW = Color(0xFFFFD60A)
