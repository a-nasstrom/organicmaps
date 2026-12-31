package app.organicmaps.wear.ui

import android.content.Context
import android.text.format.DateUtils
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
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
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearStrings
import app.organicmaps.wear.map.MapSettings
import app.organicmaps.wear.route.Composition
import app.organicmaps.wear.route.Lap
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.WorkoutAnalysis
import app.organicmaps.wear.route.WorkoutSummary
import java.text.NumberFormat
import java.util.Locale
import kotlin.math.max
import kotlin.math.roundToInt

/** The last workouts, as NavigationsScreen in the watchOS app: the shape of the way, the name, when and how far. */
@Composable
internal fun WorkoutsScreen(state: AppState, onOpen: (WorkoutSummary) -> Unit) {
    val history = state.navigator.workout.history
    val context = LocalContext.current
    var deleting by remember { mutableStateOf<WorkoutSummary?>(null) }
    LaunchedEffect(Unit) { history.load() }
    ListScreen(stringResource(R.string.history)) {
        val items = history.items
        if (items == null) plain { Waiting(Modifier.size(SPINNER)) }
        if (items?.isEmpty() == true) {
            plain { Text(stringResource(R.string.watch_no_workouts), style = MaterialTheme.typography.bodySmall) }
        }
        items.orEmpty().forEach { summary ->
            row(RowBin.ofSaved { deleting = summary }) { modifier, transformation ->
                val name = rememberOutingName(state, summary)
                FilledTonalButton(
                    onClick = { onOpen(summary) },
                    modifier = modifier,
                    transformation = transformation,
                    icon = {
                        if (summary.track.isShown) {
                            Outline(listOf(summary.track.latLons), summary.type.color, Modifier.size(THUMBNAIL))
                        } else {
                            IconSlot(THUMBNAIL) {
                                Icon(painterResource(summary.type.workoutIcon), contentDescription = null)
                            }
                        }
                    },
                    label = { Marquee(name.ifEmpty { stringResource(R.string.watch_workout) }) },
                    secondaryLabel = { Marquee(facts(context, summary)) },
                )
            }
        }
    }
    DeleteDialog(deleting != null, { deleting = null }) {
        deleting?.let(history::delete)
        deleting = null
    }
}

/** Its own name when it tells something, else the place nearest its start (the core's rule, as on watchOS: S12). */
@Composable
private fun rememberOutingName(state: AppState, summary: WorkoutSummary): String {
    var name by remember(summary.id) { mutableStateOf(summary.name) }
    LaunchedEffect(summary.id) {
        val start = summary.track.latLons
        if (start.size >=
            2
        ) {
            state.renderer.outingName(summary.name, start[0].toDouble(), start[1].toDouble()) { name = it }
        }
    }
    return name
}

// The date as the second line, under the name, as on watchOS.
private fun facts(context: Context, summary: WorkoutSummary): String = listOfNotNull(
    whenStarted(context, summary),
    PlaceTexts.distance(summary.meters),
    PlaceTexts.interval(context, minutes(summary.seconds)),
    summary.readings.averageHeartRate?.let { "♥ ${it.roundToInt()}" },
).joinToString(SEPARATOR)

private fun whenStarted(context: Context, summary: WorkoutSummary): String =
    DateUtils.formatDateTime(context, summary.startMillis, DATE_AND_TIME)

private fun minutes(seconds: Double) = (seconds / WorkoutTexts.SECONDS_PER_MINUTE).roundToInt()

/** What the summary of a workout does besides telling it. */
internal class SummaryActions(val onMap: () -> Unit, val onDelete: () -> Unit, val onDone: () -> Unit)

/**
 * What a workout did, as WorkoutSummaryScreen in the watchOS app: its totals, the charts, the zones, the surfaces, the
 * laps and the splits; the way on the map, and its deletion, offered first for a short one just ended.
 */
@Composable
internal fun WorkoutSummaryScreen(state: AppState, summary: WorkoutSummary, actions: SummaryActions) {
    val settings = state.settings
    val maxHeartRate = settings.maxHeartRate
    val analysis = remember(summary, settings) { summary.analysis(settings.splitMeters, maxHeartRate) }
    var isDeleting by remember { mutableStateOf(false) }
    var isShortKept by remember { mutableStateOf(false) }
    var composition by remember { mutableStateOf<Composition?>(null) }
    LaunchedEffect(summary.id) { state.navigator.router.compositionOf(summary) { composition = it } }
    val isJustEnded = state.navigator.arrival?.id == summary.id
    val surfaces = WearStrings.localizedType("psurface")
    ListScreen(stringResource(summaryTitle(summary))) {
        plain { Header(state, summary) }
        // A workout too short to keep, just ended: Keep or Delete side by side, Delete asking once, as on watchOS. Not
        // when the user has just chosen to save it, answering the recovery question.
        val asksAboutShort = isJustEnded && summary.isShort && !state.isRecoverySaved
        if (asksAboutShort && !isShortKept) {
            plain { Hint(R.string.watch_short_workout) }
            plain { KeepOrDelete(onKeep = { isShortKept = true }, onDelete = { isDeleting = true }) }
        }
        lines { Totals(summary, analysis, settings.imperialUnits) }
        charts(summary, analysis, maxHeartRate, settings.imperialUnits)
        composition?.let { if (surfaces.isNotEmpty()) lines { CompositionView(it) } }
        if (summary.laps.isNotEmpty()) lines { LapsTable(summary.laps) }
        if (analysis.splits.isNotEmpty()) {
            lines { SplitsTable(analysis.splits, summary.type, settings) }
        }
        // The same end as on watchOS: just ended, Done first and prominent (Save, as the phone asks when its track
        // recording stops, saves the way and is done); the way on the map; Delete, which asks once.
        if (summary.offersSaving(isJustEnded)) {
            saveRow(state, summary, actions.onDone)
        } else if (isJustEnded) {
            doneRow(actions.onDone)
        }
        if (summary.track.isShown) {
            row { modifier, transformation ->
                FilledTonalButton(
                    onClick = actions.onMap,
                    modifier = modifier,
                    transformation = transformation,
                    label = { Marquee(stringResource(R.string.search_show_on_map)) },
                )
            }
        }
        deleteRow { isDeleting = true }
    }
    DeleteDialog(isDeleting, onDismiss = { isDeleting = false }) {
        isDeleting = false
        actions.onDelete()
    }
}

// Asked once before a workout is deleted, wherever its Delete is.
@Composable
private fun DeleteDialog(visible: Boolean, onDismiss: () -> Unit, onDelete: () -> Unit) {
    ConfirmDialog(
        visible,
        stringResource(R.string.watch_delete_workout_question),
        onDismiss,
        onConfirm = onDelete,
    )
}

private fun ListRows.saveRow(state: AppState, summary: WorkoutSummary, onDone: () -> Unit) {
    row { modifier, transformation ->
        val context = LocalContext.current
        // Where it was recorded and when; as the phone's when the place has no name.
        val place = rememberOutingName(state, summary)
        val name =
            if (place.isEmpty()) {
                trackName(context, summary.startMillis)
            } else {
                place + SEPARATOR + DateUtils.formatDateTime(context, summary.startMillis, SHORT_DATE)
            }
        Button(
            onClick = {
                state.library.saveTrack(summary.track.parts, name)
                onDone()
            },
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_bookmarks), contentDescription = null) },
            label = { Marquee(stringResource(R.string.save)) },
            secondaryLabel = { Marquee(stringResource(R.string.core_my_places)) },
            colors = ButtonDefaults.buttonColors(containerColor = palette.good, contentColor = palette.fillText),
        )
    }
}

@Composable
private fun KeepOrDelete(onKeep: () -> Unit, onDelete: () -> Unit) {
    Row(
        modifier = Modifier.fillMaxWidth(KEEP_OR_DELETE_WIDTH_SHARE),
        horizontalArrangement = Arrangement.spacedBy(KEEP_OR_DELETE_GAP),
    ) {
        FilledTonalButton(
            onClick = onKeep,
            modifier = Modifier.weight(1f),
            label = { FittingMarquee(stringResource(R.string.watch_keep)) },
        )
        FilledTonalButton(
            onClick = onDelete,
            modifier = Modifier.weight(1f),
            label = { FittingMarquee(stringResource(R.string.delete)) },
            colors = removalButtonColors(),
        )
    }
}

private fun ListRows.doneRow(onDone: () -> Unit) {
    row { modifier, transformation ->
        Button(
            onClick = onDone,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_check), contentDescription = null) },
            label = { Marquee(stringResource(R.string.done)) },
            colors = ButtonDefaults.buttonColors(containerColor = palette.good, contentColor = palette.fillText),
        )
    }
}

// As the watchOS summary: a recording is one in the history too; an old workout of a kind gone from the watches is a
// workout.
internal fun summaryTitle(summary: WorkoutSummary) = when {
    summary.isReached -> R.string.trip_finished
    summary.isFree -> R.string.track_recording_title
    summary.type == null -> R.string.watch_workout
    else -> R.string.watch_navigation_stopped
}

private fun WorkoutSummary.offersSaving(isJustEnded: Boolean) = isJustEnded && isFree && track.isShown

@Composable
private fun Header(state: AppState, summary: WorkoutSummary) {
    val context = LocalContext.current
    val name = rememberOutingName(state, summary)
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 20.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        if (name.isNotEmpty()) Marquee(name, style = MaterialTheme.typography.labelMedium)
        Marquee(
            whenStarted(context, summary),
            style = MaterialTheme.typography.bodyExtraSmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

@Composable
private fun Hint(text: Int) {
    Text(
        stringResource(text),
        modifier = Modifier.fillMaxWidth(HINT_WIDTH_SHARE),
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        textAlign = TextAlign.Center,
    )
}

// What is not known is left out, rather than dashes.
@Composable
private fun Totals(summary: WorkoutSummary, analysis: WorkoutAnalysis, imperial: Boolean) {
    val context = LocalContext.current
    val number = NumberFormat.getIntegerInstance()
    val readings = summary.readings
    // The pace on foot only: an old drive is told by its speed too.
    val isSpeed = summary.type != RouteType.PEDESTRIAN
    val average = summary.meters / max(summary.seconds, 1.0)
    val pace = { speed: Double -> WorkoutTexts.pace(context, speed, imperial) }
    val speed = { value: Double -> WorkoutTexts.speed(context, value, imperial) }
    val altitude = { value: Double? -> value?.let(PlaceTexts::altitudeValue) }
    val way = { meters: Double -> meters.takeIf { it > 0 }?.let(PlaceTexts::distance) }
    val fastest = analysis.maxSpeed.takeIf { it > 0 }
    val tiles =
        listOf(
            Triple(R.string.watch_elapsed_time, Metric.Tone.TIME, WorkoutTexts.elapsed(summary.seconds)),
            Triple(R.string.placepage_distance, Metric.Tone.DISTANCE, PlaceTexts.distance(summary.meters)),
            if (isSpeed) {
                Triple(R.string.watch_average_speed, Metric.Tone.SPEED, speed(average))
            } else {
                Triple(R.string.watch_average_pace, Metric.Tone.SPEED, pace(average))
            },
            if (isSpeed) {
                Triple(R.string.watch_max_speed, Metric.Tone.SPEED, fastest?.let(speed))
            } else {
                Triple(R.string.watch_best_pace, Metric.Tone.SPEED, fastest?.let(pace))
            },
            Triple(R.string.watch_heart_rate, Metric.Tone.HEART, readings.averageHeartRate?.let(number::format)),
            Triple(R.string.watch_calories, Metric.Tone.ENERGY, readings.kcal?.let(number::format)),
            Triple(R.string.watch_steps, Metric.Tone.HEIGHT, readings.steps?.let(number::format)),
            Triple(R.string.watch_cadence, Metric.Tone.HEIGHT, summary.cadence?.let(number::format)),
            Triple(R.string.elevation_profile_ascent, Metric.Tone.HEIGHT, altitude(summary.ascent)),
            Triple(R.string.elevation_profile_descent, Metric.Tone.HEIGHT, altitude(summary.descent)),
            Triple(R.string.elevation_profile_min_elevation, Metric.Tone.HEIGHT, altitude(analysis.altitudes?.first)),
            Triple(R.string.elevation_profile_max_elevation, Metric.Tone.HEIGHT, altitude(analysis.altitudes?.second)),
            Triple(R.string.watch_uphill, Metric.Tone.HEIGHT, way(analysis.uphillMeters)),
            Triple(R.string.watch_downhill, Metric.Tone.HEIGHT, way(analysis.downhillMeters)),
        ).filter { it.third != null }
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 2.dp, vertical = 2.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        tiles.chunked(2).forEach { row ->
            Row(Modifier.withinScreen(), Arrangement.spacedBy(4.dp)) {
                row.forEach { (title, tone, value) ->
                    val isHeartRate = tone == Metric.Tone.HEART
                    ValueTile(TitledValue(title, tone.color, value.orEmpty(), isHeartRate), Modifier.weight(1f))
                }
                if (row.size == 1) Spacer(Modifier.weight(1f))
            }
        }
    }
}

private fun ListRows.charts(summary: WorkoutSummary, analysis: WorkoutAnalysis, maxHeartRate: Int, imperial: Boolean) {
    val samples = summary.samples
    val readings = summary.readings
    if (samples.count { it.heartRate != null } > 1) {
        lines { HeartRateChart(samples, readings.averageHeartRate, readings.maxHeartRate, maxHeartRate) }
        // Why the zones are missing, and where to set them.
        if (maxHeartRate <= 0) plain { Hint(R.string.watch_heart_zones_hint) }
    }
    if (analysis.zoneSeconds.any { it > 0 }) lines { Zones(analysis.zoneSeconds, maxHeartRate) }
    if (analysis.maxSpeed > 0) lines { SpeedChart(samples, analysis.maxSpeed, imperial) }
    if (samples.count { it.altitude != null } > 1) lines { AltitudeChart(samples) }
}

// The zones the workout was in, the hardest on top: the beats, a bar of its share and its time.
@Composable
private fun Zones(seconds: List<Double>, maxHeartRate: Int) {
    val context = LocalContext.current
    val longest = max(seconds.max(), 1.0)
    Table(R.string.watch_heart_rate_zones) {
        for (zone in seconds.indices.reversed().filter { seconds[it] > 0 }) {
            // The zones meet: each up to a beat below the next one's start.
            val from = (zoneStart(zone) * maxHeartRate).roundToInt()
            val to = (zoneStart(zone + 1) * maxHeartRate).roundToInt() - if (zone < seconds.lastIndex) 1 else 0
            val time = WorkoutTexts.elapsed(seconds[zone])
            val name = context.named(R.string.watch_heart_rate_zone, "${zone + 1}")
            Row(
                modifier = Modifier.withinScreen().told("$name, ${context.beats("$from–$to")}, $time"),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                Cell("$from–$to", Modifier.width(ZONE_WIDTH), MaterialTheme.colorScheme.onSurfaceVariant)
                Box(Modifier.weight(1f)) {
                    Box(
                        Modifier
                            .fillMaxWidth((seconds[zone] / longest).toFloat().coerceAtLeast(MIN_BAR))
                            .height(BAR_HEIGHT)
                            .background(ZONE_COLORS[zone], CircleShape),
                    )
                }
                Cell(time)
            }
        }
    }
}

// Edwards' zones (workout_analysis::kZoneBounds): from a half of the maximum, a tenth each.
private fun zoneStart(zone: Int) = 0.5 + zone / 10.0

@Composable
private fun LapsTable(laps: List<Lap>) {
    val context = LocalContext.current
    Table(R.string.watch_laps) {
        laps.forEachIndexed { index, lap ->
            val number = "${index + 1}"
            val length = PlaceTexts.distance(lap.meters)
            val time = WorkoutTexts.elapsed(lap.seconds)
            Row(Modifier.withinScreen().told("${context.named(R.string.watch_lap, number)}, $length, $time")) {
                Cell(number, Modifier.width(NUMBER_WIDTH), Metric.Tone.TIME.color)
                Cell(length, Modifier.weight(1f))
                Cell(time)
            }
        }
    }
}

// Each kilometer or mile, the rest by its share of one, with its pace or speed and heart rate; the fastest in orange.
@Composable
private fun SplitsTable(splits: List<WorkoutAnalysis.Split>, type: RouteType?, settings: MapSettings) {
    val context = LocalContext.current
    val isSpeed = type != RouteType.PEDESTRIAN
    val unitMeters = settings.splitMeters
    val maxHeartRate = settings.maxHeartRate
    val isImperial = settings.imperialUnits
    val unit = stringResource(if (isImperial) R.string.mi else R.string.km)
    val paceUnit = if (isSpeed) " " + WorkoutTexts.speedUnit(context, isImperial) else " /$unit"
    Table(R.string.watch_splits) {
        splits.forEachIndexed { index, split ->
            val color = if (split.isFastest) palette.accent else palette.primaryText
            val number = splitNumber(split, index, unitMeters)
            val pace = splitPace(split, isSpeed, unitMeters)
            val told =
                listOfNotNull(
                    "$number $unit",
                    pace + paceUnit,
                    split.heartRate?.let {
                        context.named(R.string.watch_heart_rate, context.beats("${it.roundToInt()}"))
                    },
                ).joinToString(", ")
            Row(Modifier.withinScreen().told(told)) {
                Cell(
                    number,
                    Modifier.width(NUMBER_WIDTH),
                    if (split.isFastest) palette.accent else palette.secondaryText,
                )
                Cell(pace, Modifier.weight(1f), color)
                split.heartRate?.let {
                    Cell("♥ ${it.roundToInt()}", color = heartColor(it, maxHeartRate, palette.heartFilled))
                }
            }
        }
    }
}

private fun splitNumber(split: WorkoutAnalysis.Split, index: Int, unitMeters: Double): String =
    if (split.meters < unitMeters * WHOLE) {
        String.format(Locale.getDefault(), "%.2f", split.meters / unitMeters)
    } else {
        "${index + 1}"
    }

// The speed of a ride, else the time a whole unit takes, of the rest too.
private fun splitPace(split: WorkoutAnalysis.Split, isSpeed: Boolean, unitMeters: Double): String = when {
    split.meters <= 0 || split.seconds <= 0 -> WorkoutTexts.NOTHING
    isSpeed -> String.format(Locale.getDefault(), "%.1f", split.meters / split.seconds * SECONDS_PER_HOUR / unitMeters)
    else -> WorkoutTexts.elapsed(split.seconds / split.meters * unitMeters)
}

@Composable
private fun Table(title: Int, rows: @Composable () -> Unit) {
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 18.dp, vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Marquee(stringResource(title), Modifier.withinScreen(), MaterialTheme.typography.labelSmall)
        rows()
    }
}

@Composable
private fun Cell(text: String, modifier: Modifier = Modifier, color: Color = palette.primaryText) {
    Text(text, modifier = modifier, style = MaterialTheme.typography.bodySmall, color = color, maxLines = 1)
}

/**
 * Of the workouts in the list and on the map, as the watchOS app colors them by the way of travel; an old one of a kind
 * gone from the watches (null) gray.
 */
internal val RouteType?.color: Color
    get() =
        when (this) {
            RouteType.BICYCLE -> Color(0xFFBF5AF2)
            null -> Color(0xFF8E8E93)
            else -> Color(0xFF30D158)
        }

/** The way of travel's icon; an old workout of a kind gone from the watches has the history's, as on watchOS. */
internal val RouteType?.workoutIcon: Int get() = this?.icon ?: R.drawable.ic_history

// The year only of a past one, as on watchOS.
private const val DATE_AND_TIME =
    DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_SHOW_TIME or DateUtils.FORMAT_ABBREV_MONTH
private const val HINT_WIDTH_SHARE = 0.85f

/** The phone's name of a track without another: when it was recorded. */
internal fun trackName(context: Context, millis: Long): String = DateUtils.formatDateTime(context, millis, TRACK_NAME)

private const val TRACK_NAME =
    DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_SHOW_TIME or DateUtils.FORMAT_SHOW_YEAR

// After the place of a recorded track: the day it was recorded.
private const val SHORT_DATE = DateUtils.FORMAT_SHOW_DATE or DateUtils.FORMAT_ABBREV_MONTH
private const val MIN_BAR = 0.04f
private const val WHOLE = 0.999
private const val SECONDS_PER_HOUR = 3600
private val SPINNER = 24.dp
private val THUMBNAIL = 30.dp
private val ZONE_WIDTH = 52.dp
private val NUMBER_WIDTH = 34.dp
private val BAR_HEIGHT = 6.dp
private val KEEP_OR_DELETE_GAP = 6.dp
private const val KEEP_OR_DELETE_WIDTH_SHARE = 0.9f
