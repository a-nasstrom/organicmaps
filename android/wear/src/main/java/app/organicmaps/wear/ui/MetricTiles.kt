package app.organicmaps.wear.ui

import android.content.Context
import android.text.format.DateFormat
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.MaterialTheme
import app.organicmaps.wear.R
import app.organicmaps.wear.core.MetricsNative
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.WorkoutKind
import app.organicmaps.wear.route.arrivalDayMark
import app.organicmaps.wear.route.shownArrivalSeconds
import java.text.NumberFormat
import java.util.Date
import java.util.Locale
import kotlin.math.roundToInt
import kotlinx.coroutines.delay

/** What the workout is, as chosen at its start: the map's style has no say (C0-7). */
internal val AppState.workoutKind: WorkoutKind
    get() = navigator.workout.kind

/** The time now, told anew each second while it is on the screen. */
@Composable
internal fun rememberSecond(): Long {
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(Unit) {
        while (true) {
            delay(SECOND_MS)
            now = System.currentTimeMillis()
        }
    }
    return now
}

/**
 * The fields of the workout, two in a row and one with the large font, as MetricTiles in the watchOS app: each its
 * title in its color over a large value. Holding one changes it.
 */
@Composable
internal fun MetricTiles(state: AppState, fields: List<Metric>, onHold: (Metric) -> Unit) {
    val now = rememberSecond()
    val context = LocalContext.current
    val columns = if (state.settings.largeFont) 1 else 2
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 2.dp, vertical = 2.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        fields.chunked(columns).forEach { row ->
            Row(Modifier.withinScreen(), Arrangement.spacedBy(4.dp)) {
                row.forEach { metric ->
                    val value = metricValue(context, state, metric, now)
                    val title = tileTitle(state, metric)
                    val shown = TitledValue(title, metric.tone.color, value, metric == Metric.HEART_RATE)
                    Tile(shown, Modifier.weight(1f), columns == 1) {
                        onHold(metric)
                    }
                }
                // A last one alone keeps its width.
                if (row.size < columns) Spacer(Modifier.weight(1f))
            }
        }
    }
}

@Composable
private fun Tile(value: TitledValue, modifier: Modifier, isLarge: Boolean, onHold: (() -> Unit)?) {
    val context = LocalContext.current
    val text = if (value.isHeartRate && value.text != WorkoutTexts.NOTHING) context.beats(value.text) else value.text
    val holding =
        if (onHold == null) {
            Modifier
        } else {
            Modifier.combinedClickable(
                onLongClickLabel = stringResource(R.string.watch_show_here),
                onLongClick = onHold,
                onClick = {},
            )
        }
    Column(
        modifier =
            modifier
                .clip(RoundedCornerShape(TILE_CORNER))
                .background(palette.cardSurface)
                .then(holding)
                .told(stringResource(value.title) + ", " + text)
                .padding(horizontal = 8.dp, vertical = 6.dp),
    ) {
        val typography = MaterialTheme.typography
        // A long title first in a smaller size, as on watchOS, then running.
        FittingMarquee(
            stringResource(value.title),
            style = if (isLarge) typography.bodySmall else typography.bodyExtraSmall,
            color = value.color,
        )
        Marquee(
            value.text,
            style = if (isLarge) typography.titleLarge else typography.labelMedium,
            color = palette.primaryText,
        )
    }
}

/** A value of a workout that is over. */
@Composable
internal fun ValueTile(value: TitledValue, modifier: Modifier) = Tile(value, modifier, isLarge = false, onHold = null)

/** A value under its title in its color; a heart rate has no unit on the screen. */
internal class TitledValue(val title: Int, val color: Color, val text: String, val isHeartRate: Boolean = false)

/** A field's value as it is shown; a dash when it is not known. */
internal fun metricValue(context: Context, state: AppState, metric: Metric, now: Long): String {
    val workout = state.navigator.workout
    val values = workout.values
    return when (metric) {
        Metric.ELAPSED_TIME -> WorkoutTexts.elapsed(workout.seconds)
        Metric.DISTANCE -> PlaceTexts.distance(values.meters)
        Metric.ASCENT -> values.ascent?.let(PlaceTexts::altitudeValue)
        Metric.ALTITUDE -> values.altitude?.let(PlaceTexts::altitudeValue)
        Metric.CLOCK_TIME -> DateFormat.getTimeFormat(context).format(Date(now))
        Metric.TIME_TO_SUNSET -> sunsetIn(context, state, now)
        in MEASURED -> measured(state, metric)
        in REMAINING -> remaining(context, state, metric, now)
        else -> speed(context, state, metric)
    } ?: WorkoutTexts.NOTHING
}

private fun speed(context: Context, state: AppState, metric: Metric): String? {
    val workout = state.navigator.workout
    val imperial = state.settings.imperialUnits
    val isCurrent = metric == Metric.CURRENT_PACE || metric == Metric.CURRENT_SPEED
    // The average over the moving time, as the summary (Snapshot::m_averageSpeed).
    val speed = (if (isCurrent) workout.values.speed else workout.values.averageSpeed) ?: return null
    return when (metric) {
        Metric.CURRENT_PACE, Metric.AVERAGE_PACE -> WorkoutTexts.pace(context, speed, imperial)
        else -> WorkoutTexts.speed(context, speed, imperial)
    }
}

private fun measured(state: AppState, metric: Metric): String? {
    val readings = state.navigator.workout.readings
    val value: Number? =
        when (metric) {
            Metric.HEART_RATE -> readings.heartRate?.roundToInt()

            Metric.HEART_RATE_ZONE -> {
                val maximum = state.settings.maxHeartRate
                val zone =
                    readings.heartRate?.takeIf { maximum > 0 }?.let { MetricsNative.nativeZone(it, maximum.toDouble()) }
                return zone?.takeIf { it > 0 }?.let { "Z$it" }
            }

            Metric.ENERGY -> readings.kcal?.roundToInt()

            else -> readings.steps
        }
    return value?.let { NumberFormat.getIntegerInstance().format(it) }
}

private fun remaining(context: Context, state: AppState, metric: Metric, now: Long): String? {
    if (metric == Metric.ARRIVAL) {
        // The watch's own arrival with the rests, else the phone's while its route is shown; "+1" on the next day.
        val navigator = state.navigator
        val own = navigator.guide.state
        val seconds = shownArrivalSeconds(own, navigator.arrivalSeconds, state.phoneArrivalSeconds) ?: return null
        val arrival = now + (seconds * MS_PER_S).toLong()
        return DateFormat.getTimeFormat(context).format(Date(arrival)) + arrivalDayMark(now, arrival)
    }
    val left = state.navigator.guide.state ?: return null
    return when (metric) {
        Metric.REMAINING_DISTANCE -> PlaceTexts.distance(left.metersLeft)

        Metric.REMAINING_TIME ->
            PlaceTexts.interval(context, (left.secondsLeft / WorkoutTexts.SECONDS_PER_MINUTE).roundToInt())

        else -> null
    }
}

// The time to the sunset where the user is; nothing when the sun is down or does not set.
private fun sunsetIn(context: Context, state: AppState, millis: Long): String? {
    val (lat, lon) = state.model.myPosition() ?: return null
    val now = millis / MS_PER_S.toLong()
    val sunset = RouterNative.nativeArrivalLight(lat, lon, now, now)[1]
    if (sunset <= now) return null
    return PlaceTexts.interval(context, ((sunset - now) / WorkoutTexts.SECONDS_PER_MINUTE).roundToInt())
}

/** The texts of a workout, as the watchOS app writes them. */
internal object WorkoutTexts {
    const val NOTHING = "–"
    const val SECONDS_PER_MINUTE = 60.0
    private const val MINUTE = 60
    private const val HOUR = 3600
    private const val METERS_PER_KM = 1000.0
    private const val METERS_PER_MILE = 1609.344

    // Slower is standing.
    private const val MAX_PACE_SECONDS = 100 * MINUTE

    /** "5:07", "1:05:07". */
    fun elapsed(seconds: Double): String {
        val total = seconds.toInt()
        val rest = String.format(Locale.US, "%02d", total % MINUTE)
        if (total < HOUR) return "${total / MINUTE}:$rest"
        return "${total / HOUR}:${String.format(Locale.US, "%02d", total % HOUR / MINUTE)}:$rest"
    }

    /** The minutes and seconds of a kilometer or a mile at a speed in meters per second: "12:05 /km". */
    fun pace(context: Context, speed: Double, imperial: Boolean): String? {
        val seconds = paceSeconds(speed, imperial) ?: return null
        return elapsed(seconds.toDouble()) + " /" + context.getString(if (imperial) R.string.mi else R.string.km)
    }

    fun paceSeconds(speed: Double, imperial: Boolean): Int? {
        if (speed <= 0) return null
        val seconds = (if (imperial) METERS_PER_MILE else METERS_PER_KM) / speed
        return if (seconds < MAX_PACE_SECONDS) seconds.roundToInt() else null
    }

    fun speed(context: Context, speed: Double, imperial: Boolean): String {
        val value = speed * HOUR / if (imperial) METERS_PER_MILE else METERS_PER_KM
        return String.format(Locale.getDefault(), "%.1f ", value) + speedUnit(context, imperial)
    }

    fun speedUnit(context: Context, imperial: Boolean): String =
        context.getString(if (imperial) R.string.miles_per_hour else R.string.kilometers_per_hour)
}

/** As the watchOS app colors the fields. */
internal val Metric.Tone.color: Color
    @Composable
    @ReadOnlyComposable
    get() =
        when (this) {
            Metric.Tone.WAY -> palette.secondaryText
            Metric.Tone.TIME -> palette.pause
            Metric.Tone.DISTANCE -> palette.good
            Metric.Tone.SPEED -> Color(0xFF64D2FF)
            Metric.Tone.HEART -> palette.heartFilled
            Metric.Tone.HEIGHT -> palette.accent
            Metric.Tone.ENERGY -> Color(0xFFFF6482)
        }

// On the approach both "left" count the way to the route's start, and say so (G7), as on watchOS; the arrival is the
// whole way's.
private fun tileTitle(state: AppState, metric: Metric): Int {
    val isToStart = state.navigator.guide.state?.isOnApproach == true
    val isLeft = metric == Metric.REMAINING_DISTANCE || metric == Metric.REMAINING_TIME
    return if (isToStart && isLeft) R.string.watch_to_start else metric.title
}

private val MEASURED = setOf(Metric.HEART_RATE, Metric.HEART_RATE_ZONE, Metric.ENERGY, Metric.STEPS)
private val REMAINING =
    setOf(Metric.REMAINING_DISTANCE, Metric.REMAINING_TIME, Metric.ARRIVAL, Metric.REMAINING_ASCENT)
private const val SECOND_MS = 1000L
private const val MS_PER_S = 1000.0
private val TILE_CORNER = 16.dp
