package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.RadioButton
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import kotlin.math.roundToInt

/** Records the way without a route, measured as a workout, as StartWorkoutScreen in the watchOS app. */
@Composable
internal fun StartWorkoutScreen(onStart: (RouteType) -> Unit) {
    ListScreen(stringResource(R.string.start_track_recording)) {
        plain {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally),
            ) {
                listOf(RouteType.PEDESTRIAN, RouteType.BICYCLE, RouteType.CAR).forEach { type ->
                    Box(
                        modifier =
                            Modifier
                                .size(TYPE_BUTTON)
                                .clip(CircleShape)
                                .background(START_GREEN)
                                .clickable(role = Role.Button) { onStart(type) },
                        contentAlignment = Alignment.Center,
                    ) {
                        Icon(painterResource(type.icon), contentDescription = null, modifier = Modifier.size(TYPE_ICON))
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

/** A workout without a route at the bottom of the map: its time and way, the heart rate under them. */
@Composable
internal fun WorkoutBar(state: AppState, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val workout = state.navigator.workout
    // Read for the seconds to pass.
    rememberSecond()
    BottomLens(onOpen, modifier, below = workout.readings.heartRate?.let { "♥ ${it.roundToInt()}" }) {
        Text(
            WorkoutTexts.elapsed(workout.seconds),
            style = MaterialTheme.typography.titleSmall,
            fontWeight = FontWeight.SemiBold,
            color = Metric.Tone.TIME.color,
            maxLines = 1,
        )
        LensDistance(workout.values.meters, ascent = null)
    }
}

private val TYPE_BUTTON = 52.dp
private val TYPE_ICON = 26.dp
private const val HINT_WIDTH_SHARE = 0.85f
