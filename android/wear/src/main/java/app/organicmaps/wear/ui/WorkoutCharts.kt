package app.organicmaps.wear.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.MetricsNative
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.Sample
import kotlin.math.max
import kotlin.math.roundToInt

/** A point of a chart: the time or the way, and what was then. */
internal data class ChartPoint(val x: Double, val y: Double)

/** The lines of the workout's charts, as the watchOS app smooths them. */
internal object ChartData {
    private const val MAX_POINTS = 120
    private const val SPEED_WINDOW_S = 30.0

    /** A centered moving average over `window` of x: smooth lines, cheap to draw. */
    fun smoothed(points: List<ChartPoint>, window: Double): List<ChartPoint> {
        if (points.size <= 2) return points
        val step = max(points.size / MAX_POINTS, 1)
        var from = 0
        var to = 0
        var sum = 0.0
        val result = ArrayList<ChartPoint>()
        for (i in points.indices step step) {
            val x = points[i].x
            while (to < points.size && points[to].x <= x + window / 2) sum += points[to++].y
            while (from < to && points[from].x < x - window / 2) sum -= points[from++].y
            result.add(ChartPoint(x, sum / max(to - from, 1)))
        }
        val last = points.last()
        if (result.last().x != last.x) result.add(ChartPoint(last.x, result.last().y))
        return result
    }

    /** Meters per second over the last half minute at each sample: GPS speeds are noisy. */
    fun speeds(samples: List<Sample>): List<ChartPoint> {
        val result = ArrayList<ChartPoint>()
        var from = 0
        for (i in 1 until samples.size) {
            val sample = samples[i]
            while (from < i - 1 && sample.seconds - samples[from].seconds > SPEED_WINDOW_S) ++from
            val time = sample.seconds - samples[from].seconds
            if (time > 0) {
                result.add(ChartPoint(sample.seconds, max(sample.meters - samples[from].meters, 0.0) / time))
            }
        }
        return result
    }
}

/** A heart rate in its zone's color; `plain` without the maximum, gray under the first zone. */
internal fun heartColor(rate: Double, maxHeartRate: Int, plain: Color): Color =
    if (maxHeartRate <= 0) plain else zoneColor(MetricsNative.nativeZone(rate, maxHeartRate.toDouble()))

/** From 1; 0 is under the first. */
internal fun zoneColor(zone: Int): Color = if (zone == 0) REST else ZONE_COLORS[zone - 1]

/** The heart rate over the workout in the zones' colors, its average dashed and told with the maximum. */
@Composable
internal fun HeartRateChart(samples: List<Sample>, average: Double?, maximum: Double?, maxHeartRate: Int) {
    // A minute's average: single readings jump by several beats, the chart shows the trend.
    val points =
        remember(samples) {
            ChartData.smoothed(
                samples.mapNotNull { s ->
                    s.heartRate?.let { ChartPoint(s.seconds, it) }
                },
                window = 60.0,
            )
        }
    val context = LocalContext.current
    val figures =
        listOfNotNull(
            average?.let { R.string.watch_average to "${it.roundToInt()}" },
            maximum?.let { R.string.watch_maximum to "${it.roundToInt()}" },
        )
    val shown = figures.joinToString(SEPARATOR) { (name, value) -> context.named(name, value) }
    val plain = palette.heartFilled
    val name = stringResource(R.string.watch_heart_rate)
    val told =
        chartInWords(name, ChartFigures(points.map { it.y }, average, maximum), context::getString) {
            context.beats("${it.roundToInt()}")
        }
    ChartCard(name, plain, shown, told) {
        drawChart(points, HEART_PADDING, level = average) { heartColor(it, maxHeartRate, plain) }
    }
}

@Composable
internal fun SpeedChart(samples: List<Sample>, maxSpeed: Double, imperial: Boolean) {
    val context = LocalContext.current
    val points = remember(samples) { ChartData.smoothed(ChartData.speeds(samples), window = 30.0) }
    val shown = context.named(R.string.watch_maximum, WorkoutTexts.speed(context, maxSpeed, imperial))
    val color = Metric.Tone.SPEED.color
    val name = stringResource(R.string.watch_speed)
    val told =
        chartInWords(name, ChartFigures(points.map { it.y }, most = maxSpeed), context::getString) {
            WorkoutTexts.speed(context, it, imperial)
        }
    ChartCard(name, color, shown, told) {
        drawChart(points, padding = 0.1, fill = true) { color }
    }
}

/** The heights over the way done. */
@Composable
internal fun AltitudeChart(samples: List<Sample>) {
    // Over 50 m: the heights of the GPS and the barometer wander by a few meters.
    val points =
        remember(samples) {
            ChartData.smoothed(samples.mapNotNull { s -> s.altitude?.let { ChartPoint(s.meters, it) } }, window = 50.0)
        }
    if (points.size < 2) return
    val heights = points.map { it.y }
    val low = PlaceTexts.altitudeValue(heights.min())
    val high = PlaceTexts.altitudeValue(heights.max())
    val color = Metric.Tone.DISTANCE.color
    val name = stringResource(R.string.watch_elevation)
    val told = chartInWords(name, ChartFigures(heights), LocalContext.current::getString, PlaceTexts::altitudeValue)
    ChartCard(name, color, "$low – $high", told) {
        drawChart(points, HEIGHT_PADDING, fill = true) { color }
    }
}

// Its title, the chart over the whole width and one short line of its figures in the middle, where the rim is narrow;
// told in one text.
@Composable
private fun ChartCard(title: String, color: Color, figures: String, told: String, draw: DrawScope.() -> Unit) {
    Column(
        modifier = Modifier.fillMaxWidth().told(told).padding(horizontal = 14.dp, vertical = 4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        Marquee(
            title,
            modifier = Modifier.fillMaxWidth().withinScreen(),
            style = MaterialTheme.typography.labelSmall,
            color = color,
        )
        Canvas(Modifier.fillMaxWidth().withinScreen().height(CHART_HEIGHT), onDraw = draw)
        if (figures.isNotEmpty()) {
            Text(
                figures,
                modifier = Modifier.withinScreen(),
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1,
            )
        }
    }
}

// The line from its lowest to its highest point with some room, each piece in the color of its value.
private fun DrawScope.drawChart(
    points: List<ChartPoint>,
    padding: Double,
    level: Double? = null,
    fill: Boolean = false,
    color: (Double) -> Color,
) {
    if (points.size < 2) return
    val low = points.minOf { it.y } - padding
    val span = max(points.maxOf { it.y } + padding - low, MIN_SPAN)
    val left = points.first().x
    val length = max(points.last().x - left, MIN_SPAN)

    fun y(value: Double) = (size.height * (1 - (value - low) / span)).toFloat()

    fun place(point: ChartPoint) = Offset((size.width * (point.x - left) / length).toFloat(), y(point.y))
    if (fill) {
        val area = Path()
        area.moveTo(0f, size.height)
        points.forEach { point -> place(point).let { area.lineTo(it.x, it.y) } }
        area.lineTo(size.width, size.height)
        area.close()
        drawPath(area, color(points.first().y).copy(alpha = AREA_ALPHA))
    }
    if (level != null) {
        drawLine(
            color(level).copy(alpha = LEVEL_ALPHA),
            Offset(0f, y(level)),
            Offset(size.width, y(level)),
            strokeWidth = 1.dp.toPx(),
            pathEffect = PathEffect.dashPathEffect(floatArrayOf(3.dp.toPx(), 3.dp.toPx())),
        )
    }
    for (i in 1 until points.size) {
        drawLine(
            color(points[i].y),
            place(points[i - 1]),
            place(points[i]),
            strokeWidth = LINE_WIDTH.toPx(),
            cap = StrokeCap.Round,
        )
    }
}

/** Of the heart rate's zones, the easiest first, as the watchOS app colors them. */
internal val ZONE_COLORS =
    listOf(Color(0xFF0A84FF), Color(0xFF30D158), Color(0xFFFFD60A), Color(0xFFFF9F0A), Color(0xFFFF453A))
private val REST = Color(0xFF8E8E93)
private const val HEART_PADDING = 10.0
private const val HEIGHT_PADDING = 10.0
private const val MIN_SPAN = 1e-6
private const val AREA_ALPHA = 0.25f
private const val LEVEL_ALPHA = 0.5f
private val CHART_HEIGHT = 56.dp
private val LINE_WIDTH = 2.dp
