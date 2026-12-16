package app.organicmaps.wear.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextAlign
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator
import kotlin.math.roundToInt

/**
 * The navigation or the workout behind the map, as NavigationStatsScreen in the watchOS app, in one list rather than
 * its pages: the four main fields, the stop and the way back right under them, what matters most ahead, the other
 * fields, the heights with the position on them. Closed when the workout ends.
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
        plain { MetricTiles(state, fields.take(MAIN_FIELDS), onField) }
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = { if (state.settings.stopConfirmation) isAsking = true else navigator.stop() },
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_close), contentDescription = null) },
                label = { Marquee(stringResource(R.string.navigation_stop_button)) },
                colors = ButtonDefaults.filledTonalButtonColors(contentColor = STOP_RED, iconColor = STOP_RED),
            )
        }
        if (navigator.canGoBackToStart) backToStartRow { isAskingBack = true }
        aheadPart(state, onAhead, onMap)
        if (fields.size > MAIN_FIELDS) plain { MetricTiles(state, fields.drop(MAIN_FIELDS), onField) }
        navigator.route?.elevation?.let { elevation ->
            plain {
                val left = navigator.guide.state?.takeIf { !it.isOnApproach }?.metersLeft
                ElevationChart(elevation, navigator.type, passedMeters = left?.let { elevation.length - it })
            }
        }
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
private fun StopDialog(visible: Boolean, isNavigating: Boolean, onDismiss: () -> Unit, onStop: () -> Unit) {
    val title = if (isNavigating) R.string.watch_stop_navigation_question else R.string.stop_track_recording
    AlertDialog(
        visible = visible,
        onDismissRequest = onDismiss,
        title = { Marquee(stringResource(title), style = MaterialTheme.typography.titleSmall) },
        confirmButton = { AlertDialogDefaults.ConfirmButton(onClick = onStop) },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = onDismiss) },
    )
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

/** "You have arrived!", or the workout stopped on the way, with the way done; its summary comes with W4.2. */
@Composable
internal fun ArrivalDialog(navigator: Navigator) {
    val context = LocalContext.current
    val arrival = navigator.arrival
    AlertDialog(
        visible = arrival != null,
        onDismissRequest = { navigator.arrival = null },
        icon = { Icon(painterResource(R.drawable.ic_route_finish), contentDescription = null) },
        title = {
            val title = if (arrival?.isReached != false) R.string.trip_finished else R.string.watch_workout
            Marquee(stringResource(title), style = MaterialTheme.typography.titleSmall)
        },
        text = {
            arrival?.let {
                val way =
                    PlaceTexts.distance(it.meters) + SEPARATOR +
                        PlaceTexts.interval(context, (it.seconds / SECONDS_PER_MINUTE).roundToInt())
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    listOf(it.name, way).filter(String::isNotEmpty).forEach { line -> Marquee(line) }
                }
            }
        },
        edgeButton = {
            AlertDialogDefaults.EdgeButton(onClick = { navigator.arrival = null }) {
                Text(stringResource(R.string.ok))
            }
        },
    )
}

private const val SECONDS_PER_MINUTE = 60.0
private const val HINT_WIDTH_SHARE = 0.85f

// At a glance on the first screen, as the first page of the watchOS app.
private const val MAIN_FIELDS = 4
private val STOP_RED = Color(0xFFFF453A)
private val AHEAD_GREEN = Color(0xFF30D158)
