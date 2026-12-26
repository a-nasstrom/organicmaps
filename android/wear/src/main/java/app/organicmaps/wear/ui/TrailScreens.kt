package app.organicmaps.wear.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.absoluteOffset
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.FilledTonalIconButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.Trail
import app.organicmaps.wear.route.TrailShape
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.min

/**
 * Where to go, as TrailsScreen in the watchOS app: a round trip, and the trails around, each with its shape, its
 * length with how hard it is, and how far it is.
 */
@Composable
internal fun TrailsScreen(state: AppState, onLoop: () -> Unit, onTrail: (Trail) -> Unit) {
    val trails = state.trails
    val settings = state.settings
    val nearbyTitle = stringResource(R.string.watch_trails_nearby)
    LaunchedEffect(Unit) { trails.find() }
    ListScreen(stringResource(R.string.watch_routes)) {
        // The trails' layers are in Layers only (S3). Where no trail fits: one of the length and difficulty asked.
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = onLoop,
                modifier = modifier,
                transformation = transformation,
                icon = { IconSlot(THUMBNAIL) { Icon(painterResource(R.drawable.ic_loop), contentDescription = null) } },
                label = { Marquee(stringResource(R.string.watch_loop_title)) },
            )
        }
        section(nearbyTitle)
        val nearby = trails.nearby
        if (nearby == null) {
            plain { Waiting(Modifier.size(SPINNER)) }
            return@ListScreen
        }
        // Of the layers turned on, all of them when none is.
        val isAll = !settings.hikingTrails && !settings.cyclingTrails
        val seen = nearby.filter { isAll || if (it.kind.isCycling) settings.cyclingTrails else settings.hikingTrails }
        if (seen.isEmpty()) {
            plain { Text(stringResource(R.string.search_not_found), style = MaterialTheme.typography.bodySmall) }
        }
        seen.forEach { trailRow(trails, it, onTrail) }
    }
}

private fun ListRows.trailRow(trails: TrailsState, trail: Trail, onTrail: (Trail) -> Unit) {
    row { modifier, transformation ->
        // Read when the row shows.
        LaunchedEffect(trail) { trails.loadShape(trail) }
        val shape = trails.shapeOf(trail)
        FilledTonalButton(
            onClick = { onTrail(trail) },
            modifier = modifier,
            transformation = transformation,
            icon = {
                if (shape == null) {
                    IconSlot(THUMBNAIL) {
                        Icon(painterResource(trail.kind.icon), contentDescription = null, tint = trailColor(trail))
                    }
                } else {
                    Outline(shape.lines, trailColor(trail), Modifier.size(THUMBNAIL))
                }
            },
            label = { Marquee(trail.name) },
            secondaryLabel = { TrailFacts(trail, shape) },
        )
    }
}

// Its length after a dot of how hard it is, and the way to it.
@Composable
private fun TrailFacts(trail: Trail, shape: TrailShape?) {
    val context = LocalContext.current
    val elevation = shape?.elevation
    // Of its chart when there are heights, else along its lines, as on watchOS.
    val length =
        (elevation?.length?.toDouble() ?: shape?.lines?.sumOf(::lineMeters)?.takeIf { it > 0 })
            ?.let(PlaceTexts::distance)
    val distance = PlaceTexts.distance(trail.distanceMeters)
    val told =
        listOfNotNull(
            length?.let { context.named(R.string.length, it) },
            context.named(R.string.placepage_distance, distance),
        ).joinToString(", ")
    Row(
        modifier = Modifier.marquee().said(told),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(5.dp),
    ) {
        if (elevation != null) DifficultyDot(elevation, trail.kind.routeType)
        if (length != null) Text(length, maxLines = 1)
        Icon(painterResource(R.drawable.ic_way_arrow), contentDescription = null, modifier = Modifier.size(TO_ICON))
        Text(distance, maxLines = 1)
    }
}

/** A trail: on the map, followed by a way of travel, its heights. Highlighted on the map while open. */
@Composable
internal fun TrailScreen(state: AppState, trail: Trail, onMap: () -> Unit) {
    val trails = state.trails
    DisposableEffect(trail) {
        trails.open(trail)
        onDispose { trails.close(trail) }
    }
    val followTitle = stringResource(R.string.navigate_track)
    ListScreen(trail.name) {
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = {
                    trails.showOnMap(trail)
                    onMap()
                },
                modifier = modifier,
                transformation = transformation,
                label = { Marquee(stringResource(R.string.search_show_on_map)) },
            )
        }
        section(followTitle)
        plain {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                // The trail's own way of travel first.
                val types = listOf(RouteType.PEDESTRIAN, RouteType.BICYCLE)
                types.sortedByDescending { it == trail.kind.routeType }.forEach { type ->
                    FilledTonalIconButton(
                        onClick = {
                            trails.follow(trail, type)
                            onMap()
                        },
                    ) { Icon(painterResource(type.icon), contentDescription = stringResource(type.title)) }
                }
            }
        }
        val previewed = trails.previewShape.takeIf { trail.isSame(trails.preview?.trail) }
        val shape = previewed ?: trails.shapeOf(trail)
        shape?.elevation?.let { lines { ElevationChart(it, trail.kind.routeType, passedMeters = shape.entryMeters) } }
    }
}

/**
 * A trail tapped on the map, as TrailPreviewCard in the watchOS app: its name, length and climbing at the bottom, a tap
 * opens it; at the lens's ends the cross, and following it from the tapped point; the other trails under the finger are
 * flipped through by the arrows at the sides of the map, right of a panel [panelWidth] wide.
 */
@Composable
internal fun BoxScope.TrailPreviewBar(state: AppState, screen: Dp, panelWidth: Dp, onOpen: () -> Unit) {
    val trails = state.trails
    val preview = trails.preview ?: return
    val trail = preview.trail
    val elevation = trails.previewShape?.elevation
    val below =
        elevation?.let {
            PlaceTexts.distance(it.length.toDouble()) + "  ↗ " + PlaceTexts.altitudeValue(it.ascent)
        }
    BottomLens(screen, onOpen, below) {
        Icon(
            painterResource(trail.kind.icon),
            contentDescription = null,
            tint = trailColor(trail),
            modifier = Modifier.size(KIND_ICON),
        )
        Text(
            trail.name,
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f, fill = false).marquee(),
        )
    }
    if (preview.trails.size > 1) {
        val places = rememberBottomPlaces(screen)
        val show = { other: TrailsState.Preview -> trails.show(other) }
        FlipButton(R.drawable.ic_chevron_left, places.previous(panelWidth), state.isDarkMap, preview.flipped(-1), show)
        FlipButton(R.drawable.ic_chevron_right, places.next, state.isDarkMap, preview.flipped(1), show)
    }
    RimButtons(
        screen,
        close = RimClose { trails.show(null) },
        startIcon = trail.kind.routeType.icon,
        onStart = { trails.follow(trail, trail.kind.routeType) },
    )
}

// Its color on the map, lighter when it is too dark for the screens.
private fun trailColor(trail: Trail): Color {
    val color = Color(trail.argb)
    return if (color.luminance() < DARK) lerp(color, Color.White, LIGHTER) else color
}

// Told by the trail it leads to.
@Composable
private fun BoxScope.FlipButton(
    icon: Int,
    at: BottomPlaces.Place,
    isDarkMap: Boolean,
    other: TrailsState.Preview,
    onShow: (TrailsState.Preview) -> Unit,
) = MapIconButton(
    icon = painterResource(icon),
    description = other.trail.name,
    isDarkMap = isDarkMap,
    place = MapPlace(Modifier.align(Alignment.Center).absoluteOffset(at.target.x, at.target.y), at.shift),
    onClick = { onShow(other) },
)

/** A way's shape, the north up, each line of latitude and longitude pairs; `start` marks where it begins. */
@Composable
internal fun Outline(lines: List<FloatArray>, color: Color, modifier: Modifier, hasStart: Boolean = false) {
    val startColor = palette.primaryText
    Canvas(modifier) {
        val first = lines.firstOrNull { it.size > 2 } ?: return@Canvas
        // Near enough to the map's projection for a few kilometers: the east scaled by the latitude.
        val east = cos(Math.toRadians(first[0].toDouble())).toFloat()
        var left = Float.MAX_VALUE
        var right = -Float.MAX_VALUE
        var bottom = Float.MAX_VALUE
        var top = -Float.MAX_VALUE
        for (line in lines) {
            for (i in line.indices step 2) {
                bottom = min(bottom, line[i])
                top = max(top, line[i])
                left = min(left, line[i + 1] * east)
                right = max(right, line[i + 1] * east)
            }
        }
        val inset = OUTLINE_INSET.toPx()
        val scale = (size.minDimension - inset * 2) / max(max(right - left, top - bottom), MIN_SPAN)
        val dx = (size.width - (right - left) * scale) / 2
        val dy = (size.height - (top - bottom) * scale) / 2

        fun place(line: FloatArray, i: Int) =
            Offset(dx + (line[i + 1] * east - left) * scale, dy + (top - line[i]) * scale)
        val path = Path()
        for (line in lines) {
            for (i in line.indices step 2) {
                val point = place(line, i)
                if (i == 0) path.moveTo(point.x, point.y) else path.lineTo(point.x, point.y)
            }
        }
        drawPath(path, color, style = Stroke(OUTLINE_WIDTH.toPx(), cap = StrokeCap.Round, join = StrokeJoin.Round))
        if (hasStart) drawCircle(startColor, START_RADIUS.toPx(), place(first, 0))
    }
}

private const val MIN_SPAN = 1e-6f
private const val DARK = 0.15f
private const val LIGHTER = 0.4f
private val SPINNER = 24.dp
private val THUMBNAIL = 30.dp
private val TO_ICON = 10.dp
private val KIND_ICON = 16.dp
private val OUTLINE_INSET = 3.dp
private val OUTLINE_WIDTH = 2.dp
private val START_RADIUS = 3.dp

private fun lineMeters(line: FloatArray): Double {
    val result = FloatArray(1)
    return (2 until line.size step 2).sumOf { i ->
        android.location.Location.distanceBetween(
            line[i - 2].toDouble(),
            line[i - 1].toDouble(),
            line[i].toDouble(),
            line[i + 1].toDouble(),
            result,
        )
        result[0].toDouble()
    }
}
