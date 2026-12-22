package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.RadioButton
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Workout
import app.organicmaps.wear.route.WorkoutKind
import kotlin.math.roundToInt

/**
 * Records the way without a route, measured as a workout of the kind chosen (a walk or a ride), as
 * StartWorkoutScreen in the watchOS app.
 */
@Composable
internal fun StartWorkoutScreen(onStart: (WorkoutKind) -> Unit) {
    ListScreen(stringResource(R.string.start_track_recording)) {
        plain {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally),
            ) {
                WorkoutKind.entries.forEach { kind ->
                    Box(
                        modifier =
                            Modifier
                                .size(TYPE_BUTTON)
                                .clip(CircleShape)
                                .background(START_GREEN)
                                .clickable(role = Role.Button) { onStart(kind) },
                        contentAlignment = Alignment.Center,
                    ) {
                        Icon(
                            painterResource(kind.icon),
                            contentDescription = stringResource(kind.title),
                            modifier = Modifier.size(TYPE_ICON),
                        )
                    }
                }
            }
        }
        plain {
            Text(
                stringResource(R.string.watch_start_workout_hint),
                modifier = Modifier.fillMaxWidth(HINT_WIDTH_SHARE),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center,
            )
        }
    }
}

/** What a field held by the user may show instead. */
@Composable
internal fun MetricChoicesScreen(state: AppState, metric: Metric, onDone: () -> Unit) {
    val kind = state.workoutKind
    val isNavigating = state.navigator.phase == Navigator.Phase.NAVIGATING
    ListScreen(stringResource(R.string.watch_show_here)) {
        state.pages.choices(metric, kind, isNavigating).forEach { choice ->
            row { modifier, transformation ->
                RadioButton(
                    selected = choice == metric,
                    onSelect = {
                        state.pages.replace(metric, choice, kind, isNavigating)
                        onDone()
                    },
                    modifier = modifier,
                    transformation = transformation,
                    label = { Marquee(stringResource(choice.title)) },
                )
            }
        }
    }
}

/** A workout without a route at the bottom of the map: its time, or that it stands, and way; the heart rate under. */
@Composable
internal fun WorkoutBar(state: AppState, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val workout = state.navigator.workout
    // Read for the seconds to pass.
    rememberSecond()
    val heartRate = workout.readings.heartRate?.let { "♥ ${it.roundToInt()}" }
    // A recovered route waits for a position too, though the workout has not lost one (run 2 N5).
    val waitsForGps = workout.isPositionLost || workout.isPauseProvisional || state.navigator.isWaitingToResume
    // Why it stands takes the line whole, the distance under it: together "Auto-pause" was cut on the xl too.
    val stands = waitsForGps || workout.isPaused
    val distance = PlaceTexts.distance(workout.values.meters).takeIf { stands }
    val below = listOfNotNull(distance, heartRate).joinToString("  ").ifEmpty { null }
    BottomLens(onOpen, modifier, below = below, isMain = true) {
        val style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.SemiBold)
        if (waitsForGps) {
            // The line whole, without its sign and smaller if need be: on the small it ran.
            FittingMarquee(
                stringResource(R.string.watch_waiting_for_gps),
                style.copy(textAlign = TextAlign.Center),
                NO_POSITION_COLOR,
            )
        } else {
            StopSign(workout)
            Text(
                if (workout.isPaused) stringResource(pauseTitle(workout)) else WorkoutTexts.elapsed(workout.seconds),
                style = style,
                color = Metric.Tone.TIME.color,
                maxLines = 1,
                modifier = Modifier.weight(1f, fill = false).marquee(),
            )
        }
        if (!stands) LensDistance(workout.values.meters, ascent = null)
    }
}

/** Why the workout stands: no position for a while, told apart from the user's stop; or a stop. */
@Composable
internal fun StopSign(workout: Workout) {
    // No position for a while, or its first seconds (a pause not settled): not the user's stop (S7).
    if (workout.isPositionLost || workout.isPauseProvisional) {
        NoPositionSign()
    } else if (workout.isPaused) {
        PausedSign(isAuto = workout.pause != Workout.WorkoutPause.BY_USER)
    }
}

/** The user's pause told apart from the automatic one, as on watchOS. */
internal fun pauseTitle(workout: Workout): Int =
    if (workout.pause == Workout.WorkoutPause.BY_USER) R.string.watch_paused else R.string.watch_auto_pause

@Composable
internal fun NoPositionSign() {
    Icon(
        painterResource(R.drawable.ic_my_location),
        contentDescription = stringResource(R.string.watch_waiting_for_gps),
        tint = NO_POSITION_COLOR,
        modifier = Modifier.size(PAUSE_ICON),
    )
}

@Composable
internal fun PausedSign(isAuto: Boolean = false) {
    Icon(
        painterResource(if (isAuto) R.drawable.ic_pause_auto else R.drawable.ic_pause),
        contentDescription = stringResource(if (isAuto) R.string.watch_auto_pause else R.string.watch_paused),
        tint = Metric.Tone.TIME.color,
        modifier = Modifier.size(PAUSE_ICON),
    )
}

/** The way of an earlier workout on the map, as WayPreviewCard in the watchOS app: hidden, opened or followed. */
@Composable
internal fun BoxScope.WayPreviewBar(state: AppState, screen: Dp, onOpen: () -> Unit) {
    val way = state.trails.way ?: return
    val name = way.name.ifEmpty { stringResource(R.string.watch_workout) }
    val below = PlaceTexts.distance(way.meters) + way.ascent?.let { "  ↗ " + PlaceTexts.altitudeValue(it) }.orEmpty()
    BottomLens(onOpen, Modifier.align(Alignment.BottomCenter), below = below) {
        Icon(
            painterResource(way.type.workoutIcon),
            contentDescription = null,
            tint = way.type.color,
            modifier = Modifier.size(KIND_ICON),
        )
        Marquee(name, Modifier.weight(1f, fill = false), style = MaterialTheme.typography.labelMedium)
    }
    RimButtons(
        screen,
        onClose = { state.trails.show(null) },
        startIcon = way.followedType.icon,
        onStart = { state.trails.followWay(name) },
    )
}

/** A recording came back to where it began: its end is offered. */
@Composable
internal fun BackAtStartDialog(navigator: Navigator) {
    val workout = navigator.workout
    AlertDialog(
        visible = workout.isBackAtStart,
        onDismissRequest = { workout.isBackAtStart = false },
        title = {
            Text(
                stringResource(R.string.watch_back_at_start),
                style = MaterialTheme.typography.bodyMedium,
                textAlign = TextAlign.Center,
            )
        },
        confirmButton = { AlertDialogDefaults.ConfirmButton(onClick = navigator::stop) },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = { workout.isBackAtStart = false }) },
    )
}

/**
 * A workout the killed app left: going on with it, saving it as it was or deleting it (owner's choice 5: always asked).
 * A navigation is called so, as the journal tells. In the same order as on watchOS: Continue first and prominent,
 * Delete last and red, away from it.
 */
@Composable
internal fun RecoveryDialog(state: AppState) {
    val navigator = state.navigator
    val recovered = navigator.recovered
    var isAskingDelete by remember { mutableStateOf(false) }
    DeleteRecoveredDialog(
        visible = recovered != null && isAskingDelete,
        onDelete = {
            isAskingDelete = false
            navigator.deleteRecovered()
        },
        onDismiss = { isAskingDelete = false },
    )
    AlertDialog(
        visible = recovered != null && !isAskingDelete,
        // Only an answer ends it: the workout stays paused until then.
        onDismissRequest = {},
        title = {
            Text(
                stringResource(
                    if (recovered?.isNavigation == true) {
                        R.string.watch_navigation_interrupted
                    } else {
                        R.string.watch_workout_interrupted
                    },
                ),
                style = MaterialTheme.typography.bodyMedium,
                textAlign = TextAlign.Center,
                maxLines = Int.MAX_VALUE,
            )
        },
    ) {
        item {
            Button(
                onClick = navigator::resumeRecovered,
                modifier = Modifier.fillMaxWidth(),
                label = { Text(stringResource(R.string.continue_button)) },
                colors = ButtonDefaults.buttonColors(containerColor = CONTINUE_GREEN),
            )
        }
        item {
            FilledTonalButton(
                onClick = {
                    // Kept by the user's choice: its summary does not ask again whether to keep a short one.
                    state.isRecoverySaved = true
                    navigator.saveRecovered()
                    if (navigator.arrival == null) state.isRecoverySaved = false
                },
                modifier = Modifier.fillMaxWidth(),
                label = { Text(stringResource(R.string.save)) },
            )
        }
        item {
            FilledTonalButton(
                onClick = { isAskingDelete = true },
                modifier = Modifier.fillMaxWidth(),
                label = { Text(stringResource(R.string.delete)) },
                colors = ButtonDefaults.filledTonalButtonColors(contentColor = STOP_RED),
            )
        }
    }
}

// Deleting a recovered workout cannot be undone: asked once more, as on watchOS.
@Composable
private fun DeleteRecoveredDialog(visible: Boolean, onDelete: () -> Unit, onDismiss: () -> Unit) {
    AlertDialog(
        visible = visible,
        onDismissRequest = onDismiss,
        title = {
            Text(
                stringResource(R.string.watch_delete_interrupted_question),
                style = MaterialTheme.typography.bodyMedium,
                textAlign = TextAlign.Center,
                maxLines = Int.MAX_VALUE,
            )
        },
        confirmButton = { AlertDialogDefaults.ConfirmButton(onClick = onDelete) },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = onDismiss) },
    )
}

private val PAUSE_ICON = 14.dp
private val NO_POSITION_COLOR = Color(0xFFFF9F0A)
private val KIND_ICON = 16.dp
private val CONTINUE_GREEN = Color(0xFF30D158)

private val TYPE_BUTTON = 52.dp
private val TYPE_ICON = 26.dp
private const val HINT_WIDTH_SHARE = 0.85f
