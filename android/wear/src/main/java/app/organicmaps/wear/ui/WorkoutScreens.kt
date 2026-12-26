package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.PaddingValues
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
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonColors
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LocalTextStyle
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.RadioButton
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Workout
import app.organicmaps.wear.route.WorkoutKind

/**
 * Records the way without a route, measured as a workout of the kind chosen (a walk or a ride), as
 * StartWorkoutScreen in the watchOS app.
 */
@Composable
internal fun StartWorkoutScreen(onStart: (WorkoutKind) -> Unit) {
    ListScreen(stringResource(R.string.start_track_recording), form = ListForm.SHORT) {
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
                                .background(palette.goodSurface)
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

@Composable
internal fun NoPositionSign(size: Dp = PAUSE_ICON) {
    Icon(
        painterResource(R.drawable.ic_my_location),
        contentDescription = stringResource(R.string.watch_waiting_for_gps),
        tint = palette.accent,
        modifier = Modifier.size(size),
    )
}

/** The user's pause told apart from the automatic one, as on watchOS. */
@Composable
internal fun PausedSign(isAuto: Boolean, size: Dp = PAUSE_ICON) {
    Icon(
        painterResource(if (isAuto) R.drawable.ic_pause_auto else R.drawable.ic_pause),
        contentDescription = stringResource(if (isAuto) R.string.watch_auto_pause else R.string.watch_paused),
        tint = Metric.Tone.TIME.color,
        modifier = Modifier.size(size),
    )
}

/** The way of an earlier workout on the map, as WayPreviewCard in the watchOS app: hidden, opened or followed. */
@Composable
internal fun BoxScope.WayPreviewBar(state: AppState, screen: Dp, onOpen: () -> Unit) {
    val way = state.trails.way ?: return
    val name = way.name.ifEmpty { stringResource(R.string.watch_workout) }
    val below = PlaceTexts.distance(way.meters) + way.ascent?.let { "  ↗ " + PlaceTexts.altitudeValue(it) }.orEmpty()
    BottomLens(screen, onOpen, Modifier.align(Alignment.BottomCenter), below = below) {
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
    ConfirmDialog(
        workout.isBackAtStart,
        stringResource(R.string.watch_back_at_start),
        { workout.isBackAtStart = false },
        onConfirm = navigator::stop,
    )
}

/**
 * A workout the killed app left: going on with it, saving it as it was or deleting it (owner's choice 5: always asked).
 * A navigation is called so, as the journal tells. Continue is the main answer, Delete is red and asks once more.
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
    val isNavigation = recovered?.isNavigation == true
    val question = if (isNavigation) R.string.watch_navigation_interrupted else R.string.watch_workout_interrupted
    val colors = ButtonDefaults.buttonColors(containerColor = palette.good)
    AnswerDialog(
        visible = recovered != null && !isAskingDelete,
        question = { QuestionText(stringResource(question)) },
        // Only an answer ends it: the workout stays paused until then.
        onDismiss = {},
        answer = { MainAnswer(R.string.continue_button, navigator::resumeRecovered, colors = colors) },
    ) {
        // Beside each other: all the answers are seen at once.
        plain {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                HalfAnswer(R.string.save, ButtonDefaults.filledTonalButtonColors(), Modifier.weight(1f)) {
                    // Kept by the user's choice: its summary does not ask again whether to keep a short one.
                    state.isRecoverySaved = true
                    navigator.saveRecovered()
                    if (navigator.arrival == null) state.isRecoverySaved = false
                }
                HalfAnswer(R.string.delete, removalButtonColors(), Modifier.weight(1f)) { isAskingDelete = true }
            }
        }
    }
}

@Composable
private fun HalfAnswer(label: Int, colors: ButtonColors, modifier: Modifier, onClick: () -> Unit) {
    FilledTonalButton(onClick, modifier, colors = colors, contentPadding = HALF_PADDING) {
        FittingMarquee(stringResource(label), LocalTextStyle.current.copy(textAlign = TextAlign.Center))
    }
}

// Deleting a recovered workout cannot be undone: asked once more, as on watchOS.
@Composable
private fun DeleteRecoveredDialog(visible: Boolean, onDelete: () -> Unit, onDismiss: () -> Unit) {
    ConfirmDialog(visible, stringResource(R.string.watch_delete_interrupted_question), onDismiss, onConfirm = onDelete)
}

private val HALF_PADDING = PaddingValues(horizontal = 10.dp)
private val PAUSE_ICON = 14.dp
private val KIND_ICON = 16.dp

private val TYPE_BUTTON = 52.dp
private val TYPE_ICON = 26.dp
private const val HINT_WIDTH_SHARE = 0.85f
