package app.organicmaps.wear.ui

import android.os.SystemClock
import android.text.format.DateFormat
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.absoluteOffset
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.AbsoluteAlignment
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.GuidanceStep
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Workout
import java.util.Date
import kotlin.math.roundToInt

/**
 * With the wrist down, as AlwaysOnScreen in the watchOS app: no map, which would light many pixels for a glance, only
 * what to do next, light on black, by the same guidance as the bright screen, and what is left in minutes. Without a
 * navigation, the time and an arrival not seen yet. Raising the wrist shows the map.
 */
@Composable
internal fun AlwaysOnScreen(navigator: Navigator, ambient: Ambient) {
    // A few pixels around the middle, another way each minute.
    val shift = if (ambient.movesPixels) SHIFTS[ambient.minute % SHIFTS.size] else SHIFTS[0]
    Box(Modifier.fillMaxSize().background(Color.Black)) {
        Box(Modifier.fillMaxSize().offset(shift.first.dp, shift.second.dp)) {
            if (navigator.phase == Navigator.Phase.NAVIGATING) {
                Glance(navigator, ambient)
                return@Box
            }
            if (navigator.workout.isRunning) {
                WorkoutGlance(navigator.workout, ambient)
                return@Box
            }
            Column(Modifier.align(Alignment.Center), horizontalAlignment = Alignment.CenterHorizontally) {
                Clock(ambient, MaterialTheme.typography.displayMedium)
                if (navigator.arrival?.isReached == true) {
                    Text(
                        stringResource(R.string.trip_finished),
                        style = MaterialTheme.typography.titleMedium,
                        color = palette.good,
                        textAlign = TextAlign.Center,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
        }
    }
}

// Told anew each minute: the time with it.
@Composable
private fun Clock(ambient: Ambient, style: TextStyle, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val time = remember(ambient) { DateFormat.getTimeFormat(context).format(Date()) }
    Text(time, style = style, color = DIM, modifier = modifier)
}

// The minutes and the way, told anew each minute: the positions between would light the screen for nothing.
@Composable
private fun WorkoutGlance(workout: Workout, ambient: Ambient) {
    val context = LocalContext.current
    val (minutes, way, heartRate) =
        remember(ambient) {
            Triple(
                PlaceTexts.interval(context, (workout.seconds / WorkoutTexts.SECONDS_PER_MINUTE).toInt()),
                PlaceTexts.distance(workout.values.meters),
                workout.readings.heartRate,
            )
        }
    Column(
        modifier = Modifier.fillMaxSize().padding(vertical = 14.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.SpaceBetween,
    ) {
        Clock(ambient, MaterialTheme.typography.labelMedium)
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            StopSign(workout)
            Text(minutes, style = MaterialTheme.typography.displaySmall, color = Metric.Tone.TIME.color)
            Text(way, style = MaterialTheme.typography.titleLarge, color = DIM)
        }
        val heart = heartRate?.let { "♥ ${it.roundToInt()}" }.orEmpty()
        Text(heart, Modifier.saidInWords(heart), style = MaterialTheme.typography.labelMedium)
    }
}

@Composable
private fun Glance(navigator: Navigator, ambient: Ambient) {
    val guide = navigator.guide
    var shown by remember { mutableStateOf(GlanceContent(guide.step(), guide.state)) }
    LaunchedEffect(Unit) {
        var last = SystemClock.elapsedRealtime()
        snapshotFlow { GlanceContent(guide.step(), guide.state) }.collect { new ->
            val now = SystemClock.elapsedRealtime()
            if (new.isDue(shown, now - last)) {
                shown = new
                last = now
            }
        }
    }
    Column(
        modifier = Modifier.fillMaxSize().padding(vertical = 14.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.SpaceBetween,
    ) {
        Clock(ambient, MaterialTheme.typography.labelMedium)
        // The turn is the last position's: the GPS's state instead (V-17).
        if (navigator.workout.isPositionLost) {
            Text(
                stringResource(R.string.watch_waiting_for_gps),
                style = MaterialTheme.typography.titleMedium,
                color = palette.accent,
                textAlign = TextAlign.Center,
                modifier = Modifier.fillMaxWidth(STEP_WIDTH_SHARE),
            )
        } else {
            shown.step?.let { Step(it) }
        }
        // The sign above, not beside: a long way left takes the round screen's whole width here.
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            // The lost position is told in the turn's place.
            if (!navigator.workout.isPositionLost) StopSign(navigator.workout)
            shown.state?.let { Left(it) }
        }
    }
}

// The turn large with its distance and street; a state of the guidance with its sign.
@Composable
private fun Step(step: GuidanceStep) {
    val turn = (step as? GuidanceStep.NextTurn)?.state
    Column(
        modifier = Modifier.fillMaxWidth(STEP_WIDTH_SHARE),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box {
            step.mapIcon?.let { MapIconView(it, SIGN, isOutline = true) } ?: Icon(
                painterResource(step.icon),
                contentDescription = null,
                modifier = Modifier.size(SIGN),
                tint = color(step),
            )
            if (turn != null && turn.roundaboutExit > 0) {
                Text(
                    turn.roundaboutExit.toString(),
                    style = MaterialTheme.typography.labelMedium,
                    modifier = Modifier.align(AbsoluteAlignment.BottomRight).absoluteOffset(x = 8.dp),
                )
            }
        }
        if (turn == null) {
            Text(
                step.text(LocalContext.current),
                style = MaterialTheme.typography.titleMedium,
                color = color(step),
                textAlign = TextAlign.Center,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            return
        }
        Text(
            PlaceTexts.distance(turn.metersToTurn),
            style = MaterialTheme.typography.displayMedium,
            fontWeight = FontWeight.Medium,
            maxLines = 1,
        )
        if (turn.nextStreet.isNotEmpty()) {
            Text(
                turn.nextStreet,
                style = MaterialTheme.typography.bodyMedium,
                color = DIM,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

@Composable
private fun Left(state: NavigationState) {
    val minutes = (state.secondsLeft / SECONDS_PER_MINUTE).roundToInt()
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(
            PlaceTexts.interval(LocalContext.current, minutes),
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
        )
        Text(
            PlaceTexts.distance(state.metersLeft),
            style = MaterialTheme.typography.labelMedium,
            color = if (state.isOnApproach) palette.good else DIM,
            maxLines = 1,
        )
    }
}

/** What the dimmed screen tells, and when it is worth lighting it anew (AlwaysOnScreen.interval in the watchOS app). */
internal data class GlanceContent(val step: GuidanceStep?, val state: NavigationState?) {
    /**
     * At once for a state of the guidance, a new turn or a turn that is near (the core's, wearable::screen::IsTurnNear,
     * as on watchOS); else now and then.
     */
    fun isDue(
        shown: GlanceContent,
        millisSince: Long,
        isNear: (Double) -> Boolean = WearMapNative::nativeIsTurnNear,
    ): Boolean {
        // Off the route but not for sure yet: the last turn rather than nothing.
        if (this == shown || step == null) return false
        if (millisSince >= FAR_MS) return true
        val turn = (step as? GuidanceStep.NextTurn)?.state ?: return step != shown.step
        val old = (shown.step as? GuidanceStep.NextTurn)?.state ?: return true
        return turn.turn != old.turn || turn.nextStreet != old.nextStreet || isNear(turn.metersToTurn)
    }

    private companion object {
        const val FAR_MS = 10_000L
    }
}

@Composable
private fun color(step: GuidanceStep): Color = when (step.tone) {
    GuidanceStep.Tone.PLACE ->
        step.mapIcon?.colors(LocalMapView.current)?.onBlack
            ?: (step as? GuidanceStep.Near)?.let { aheadColor(it.point.kind) } ?: DIM

    GuidanceStep.Tone.GOOD -> palette.good

    GuidanceStep.Tone.NOTICE -> palette.accent

    GuidanceStep.Tone.WARNING -> palette.danger
}

private val SHIFTS = listOf(0 to 0, 3 to 2, -3 to -2, -2 to 3, 2 to -3)
private const val SECONDS_PER_MINUTE = 60.0
private const val STEP_WIDTH_SHARE = 0.8f
private val SIGN = 48.dp
private val DIM = Color(0xFFB0B0B0)
