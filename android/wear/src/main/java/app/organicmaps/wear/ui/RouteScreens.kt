package app.organicmaps.wear.ui

import android.content.Context
import android.text.format.DateFormat
import android.text.format.Formatter
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListSubHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.route.Elevation
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteData
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.arrivalDayMark
import app.organicmaps.wear.route.canReverse
import app.organicmaps.wear.route.changeType
import app.organicmaps.wear.route.followFromStart
import app.organicmaps.wear.route.letterOfStop
import app.organicmaps.wear.route.moveStop
import app.organicmaps.wear.route.removeFinish
import app.organicmaps.wear.route.removeStop
import app.organicmaps.wear.route.reverse
import app.organicmaps.wear.route.swapStartAndFinish
import java.util.Date
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * The planned route, as RouteOverviewScreen in the watchOS app: the way of travel; its time at the user's pace and
 * length, the arrival and the light then; Cancel, the reverse, the way to the map and Go; the approach to a chosen
 * start; the maps it lacks along; its points, each to move or remove, and the next destination; its heights; its
 * surfaces and ways.
 */
@Composable
internal fun RouteOverviewScreen(state: AppState, onMap: () -> Unit, onAppend: () -> Unit, onClose: () -> Unit) {
    val navigator = state.navigator
    var choosing by remember { mutableStateOf<Pair<Navigator.Point, Navigator.PointKind>?>(null) }
    // Closed when the route goes, as the watchOS screen.
    LaunchedEffect(navigator.phase, navigator.startPoint) {
        val isPlanning = navigator.phase != Navigator.Phase.IDLE && navigator.phase != Navigator.Phase.NAVIGATING
        if (!isPlanning && navigator.startPoint == null) onClose()
    }
    val missingTitle = stringResource(R.string.watch_maps_missing_along)
    // The time, the length and what to do with the route are in sight as the screen opens.
    ListScreen(overviewTitle(navigator), form = ListForm.TIGHT) {
        plain { TypePicker(navigator) }
        plain { Summary(navigator) }
        plain { Actions(state, onMap) }
        daylight(navigator)
        nearestEntry(navigator)
        approach(navigator)
        missingAlong(state, missingTitle)
        // Along a trail or a track there is nothing to move or remove; the empty finish is chosen on the map.
        points(navigator, onChooseFinish = onClose) { if (!navigator.isFollowingTrack) choosing = it }
        if (navigator.canAppendDestination) appendRow(navigator, onAppend)
        // Not of the route planned before while another is built.
        val route = navigator.route?.takeIf { navigator.phase == Navigator.Phase.PREVIEW }
        route?.elevation?.let { elevation -> lines { ElevationChart(elevation, navigator.type) } }
        route?.composition?.let { composition -> lines { CompositionView(composition) } }
    }
    PointDialog(navigator, choosing) { choosing = null }
}

// The points chosen next go after the finish.
private fun ListRows.appendRow(navigator: Navigator, onAppend: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = {
                navigator.isAppending = true
                onAppend()
            },
            modifier = modifier,
            transformation = transformation,
            icon = {
                Icon(painterResource(R.drawable.ic_route_add_next), contentDescription = null, tint = palette.flagTo)
            },
            label = { Marquee(stringResource(R.string.route_add_destination)) },
        )
    }
}

// Where the route goes; what Go waits for while it does, seen above the button.
@Composable
private fun overviewTitle(navigator: Navigator): String {
    if (navigator.canStart && navigator.isWaitingForPosition) return stringResource(R.string.watch_waiting_for_gps)
    return navigator.destination?.name ?: stringResource(R.string.p2p_from_here)
}

// Cancel, the phone's reverse, the way to the map and Go, round and small, in the list: nothing stays over the heights
// below. While the route is built all but Cancel stay, not usable: nothing moves under the finger.
@Composable
private fun Actions(state: AppState, onMap: () -> Unit) {
    val navigator = state.navigator
    val isBuilding = navigator.phase == Navigator.Phase.BUILDING
    val isReady = navigator.phase == Navigator.Phase.PREVIEW
    Row(Modifier.fillMaxWidth().padding(horizontal = ACTIONS_PADDING), Arrangement.Center) {
        ActionCircle(R.drawable.ic_close, R.string.cancel) {
            state.goBack(if (isBuilding) RouteStep.Building else RouteStep.Ready)
        }
        if (isBuilding || navigator.canReverse || navigator.canSwap) {
            ActionCircle(
                R.drawable.ic_swap_vert,
                R.string.reverse_route,
                RoundLook(isEnabled = !isBuilding),
                onClick = if (navigator.canReverse) navigator::reverse else navigator::swapStartAndFinish,
            )
        }
        if (isReady || isBuilding) {
            ActionCircle(R.drawable.ic_map, R.string.search_show_on_map, RoundLook(isEnabled = isReady), onMap)
            if (navigator.type.isNavigable) StartCircle(navigator)
        }
    }
}

// Green as on the phone. Pressed without a recent position it is the wait, a tap cancels it: the title tells what is
// waited for. Not of the ruler, which only measures.
@Composable
private fun RowScope.StartCircle(navigator: Navigator) {
    if (navigator.canStart && navigator.isWaitingForPosition) {
        ActionCircle(null, R.string.cancel, onClick = navigator::cancelWaitingForPosition)
        return
    }
    val main = if (navigator.canStart) rememberMainAction(R.string.p2p_start, navigator::start) else null
    val look = RoundLook(main, RoundLook.Fill.GOOD, navigator.canStart)
    ActionCircle(navigator.type.icon, R.string.p2p_start, look, navigator::start)
}

// Without an icon, the spinner.
@Composable
private fun RowScope.ActionCircle(icon: Int?, label: Int, look: RoundLook = RoundLook(), onClick: () -> Unit) {
    val name = stringResource(label)
    val main = look.main
    val isGood = look.fill == RoundLook.Fill.GOOD
    val fill = if (isGood) palette.goodSurface else palette.primaryText.copy(alpha = ACTION_ALPHA)
    Box(
        (main?.modifier ?: Modifier)
            // Narrower where all four are not as wide as a finger needs: the round rim is beside them.
            .weight(1f, fill = false)
            .size(touchTarget())
            .clickable(look.isEnabled, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = name },
        contentAlignment = Alignment.Center,
    ) {
        val shade = if (look.isEnabled) Modifier else Modifier.alpha(DISABLED_ALPHA)
        Box(shade.size(ACTION_CIRCLE).background(fill, CircleShape), Alignment.Center) {
            val face =
                @Composable {
                    if (icon == null) {
                        Waiting(Modifier.size(ACTION_CIRCLE_ICON))
                    } else {
                        Icon(painterResource(icon), null, Modifier.size(ACTION_CIRCLE_ICON), palette.primaryText)
                    }
                }
            if (main == null) face() else main.Hint(face)
        }
    }
}

// A trail or a track entered at its nearest point, its start far: said, with the start offered instead (G3), as on
// watchOS.
private fun ListRows.nearestEntry(navigator: Navigator) {
    if (navigator.phase != Navigator.Phase.PREVIEW || !navigator.entersAtNearest) return
    plain {
        Marquee(
            stringResource(R.string.watch_from_nearest_point),
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = navigator::followFromStart,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(R.string.watch_from_start)) },
        )
    }
}

// On foot, by bicycle and the ruler, in the phone's order; the chosen one highlighted.
@Composable
private fun TypePicker(navigator: Navigator) {
    Row(
        modifier =
            Modifier
                .fillMaxWidth()
                .padding(horizontal = 8.dp)
                .background(palette.primaryText.copy(alpha = PICKER_ALPHA), CircleShape)
                .padding(3.dp),
        horizontalArrangement = Arrangement.SpaceEvenly,
    ) {
        RouteType.PICKER_ORDER.forEach { type ->
            val selected = type == navigator.type
            Box(
                modifier =
                    Modifier
                        .weight(1f)
                        .height(TYPE_HEIGHT)
                        .background(
                            if (selected) palette.primaryText.copy(alpha = SELECTED_ALPHA) else Color.Transparent,
                            CircleShape,
                        )
                        .selectable(selected, role = Role.RadioButton) { navigator.changeType(type) },
                contentAlignment = Alignment.Center,
            ) {
                // Its name read aloud, as on watchOS: the icons had none.
                Icon(
                    painterResource(type.icon),
                    contentDescription = stringResource(type.title),
                    tint = if (selected) palette.action else MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.size(TYPE_ICON),
                )
            }
        }
    }
}

// Its time at the user's pace and length, the arrival in the color of the light then; while building, the spinner.
@Composable
private fun Summary(navigator: Navigator) {
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) { if (navigator.phase == Navigator.Phase.BUILDING) Building() else Totals(navigator) }
}

// Under the buttons, to leave them in sight.
private fun ListRows.daylight(navigator: Navigator) {
    val daylight = navigator.daylight.takeIf { navigator.phase == Navigator.Phase.PREVIEW } ?: return
    plain {
        Text(
            daylightText(LocalContext.current, daylight),
            style = MaterialTheme.typography.bodySmall,
            color = daylight.color,
            textAlign = TextAlign.Center,
            modifier = Modifier.marquee(),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

private val Navigator.Daylight.color: Color
    @Composable get() = if (isDark) palette.danger else palette.accent

@Composable
private fun Building() {
    Waiting(Modifier.size(SPINNER))
    Marquee(stringResource(R.string.watch_route_calculating), style = MaterialTheme.typography.bodySmall)
}

@Composable
private fun Totals(navigator: Navigator) {
    val context = LocalContext.current
    val route = navigator.route
    if (route == null) {
        Text(stringResource(R.string.choose_destination), style = MaterialTheme.typography.bodySmall)
        return
    }
    if (navigator.type == RouteType.RULER) {
        Text(PlaceTexts.distance(route.distanceMeters), style = MaterialTheme.typography.titleMedium)
        return
    }
    val minutes = (route.timeSeconds / SECONDS_PER_MINUTE).roundToInt()
    val length = PlaceTexts.interval(context, minutes) + SEPARATOR + PlaceTexts.distance(route.distanceMeters)
    Text(
        length,
        style = MaterialTheme.typography.titleMedium,
        textAlign = TextAlign.Center,
        modifier = Modifier.marquee().saidInWords(length),
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
    // After the approach too, with the user's rests; "+1" on the next day.
    val now = System.currentTimeMillis()
    val arrival = now + (navigator.arrivalSeconds * MS_PER_S).toLong()
    val time = DateFormat.getTimeFormat(context).format(Date(arrival)) + arrivalDayMark(now, arrival)
    Text(
        time,
        modifier = Modifier.said(context.named(R.string.watch_arrival, time)),
        style = MaterialTheme.typography.bodySmall,
        color = navigator.daylight?.color ?: MaterialTheme.colorScheme.onSurfaceVariant,
    )
}

internal fun daylightText(context: Context, daylight: Navigator.Daylight): String {
    val warning = context.getString(daylight.light.warning)
    if (daylight.sunsetMillis <= 0) return warning
    return warning + SEPARATOR + context.getString(R.string.watch_sunset) + " " +
        DateFormat.getTimeFormat(context).format(Date(daylight.sunsetMillis))
}

internal val Navigator.Light.warning: Int
    get() =
        when (this) {
            Navigator.Light.AFTER_DARK -> R.string.watch_arrival_after_dark
            Navigator.Light.NEAR_SUNSET -> R.string.watch_arrival_near_sunset
            else -> R.string.watch_arrival_after_sunset
        }

// The way from the user to a chosen start, in green as on the map.
private fun ListRows.approach(navigator: Navigator) {
    val route = navigator.route?.takeIf { navigator.phase == Navigator.Phase.PREVIEW } ?: return
    if (route.approach.distanceMeters <= 0) return
    approachRow(route)
    // Before the start: whether the workout takes it in.
    toggle(
        R.string.watch_approach_in_workout,
        navigator.includesApproachInWorkout,
        R.string.watch_approach_in_workout_hint,
    ) {
        navigator.includeApproachInWorkout(it)
    }
}

private fun ListRows.approachRow(route: RouteData) {
    plain {
        val context = LocalContext.current
        val minutes = (route.approach.timeSeconds / SECONDS_PER_MINUTE).roundToInt()
        Column(modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 4.dp)) {
            Marquee(stringResource(R.string.watch_to_start), style = MaterialTheme.typography.labelSmall)
            val length =
                PlaceTexts.distance(route.approach.distanceMeters) + SEPARATOR + PlaceTexts.interval(context, minutes)
            Text(
                length,
                style = MaterialTheme.typography.bodySmall,
                color = palette.good,
                modifier = Modifier.marquee().saidInWords(length),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

// The maps along a route built without them, to download, as MissingMapsSection.
private fun ListRows.missingAlong(state: AppState, title: String) {
    val missing = state.navigator.missingMaps?.takeIf { !it.blocksRoute } ?: return
    section(title)
    missingMapRows(state, missing.ids)
}

/**
 * The maps of the ids with their sizes; a tap downloads one, also again; its progress while it comes, why it failed.
 */
internal fun ListRows.missingMapRows(state: AppState, ids: List<String>) {
    ids.forEach { id ->
        row { modifier, transformation ->
            val context = LocalContext.current
            var name by remember(id) { mutableStateOf(id) }
            var size by remember(id) { mutableStateOf(0L) }
            LaunchedEffect(id) {
                state.maps.withCatalog({ Catalog.node(id) }) { node ->
                    node?.let {
                        name = it.name
                        size = it.sizeBytes
                    }
                }
            }
            val download = state.maps.downloads.states[id]
            val failure = state.maps.downloads.failures[id]
            FilledTonalButton(
                onClick = { state.maps.tap(id, name, downloadTap(download, failure)) },
                enabled = download == null || download == MapDownloads.State.Failed,
                modifier = modifier,
                transformation = transformation,
                icon = { StatusIcon(download, isStored = false, failure = failure) },
                label = { Marquee(name) },
                secondaryLabel = {
                    Marquee(
                        download?.let { statusText(context, it, failure) }
                            ?: Formatter.formatShortFileSize(context, size),
                    )
                },
            )
        }
    }
}

// The start, the stops lettered, the finish; a tap offers to move or remove one.
private fun ListRows.points(
    navigator: Navigator,
    onChooseFinish: () -> Unit,
    onChoose: (Pair<Navigator.Point, Navigator.PointKind>) -> Unit,
) {
    val start = navigator.startPoint
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = { start?.let { onChoose(it to Navigator.PointKind.START) } },
            modifier = modifier,
            transformation = transformation,
            // The user's position, or the A of a chosen start, as on watchOS.
            icon = {
                if (start == null) {
                    Icon(painterResource(R.drawable.ic_my_location), contentDescription = null, tint = palette.position)
                } else {
                    Letter("A", palette.position, palette.positionRim)
                }
            },
            label = { PointLabel(start?.name, R.string.p2p_your_location) },
        )
    }
    navigator.stops.forEachIndexed { index, stop ->
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = { onChoose(stop to Navigator.PointKind.STOP) },
                modifier = modifier,
                transformation = transformation,
                icon = { Letter(navigator.letterOfStop(index), STOP_ORANGE) },
                label = { Marquee(stop.name) },
            )
        }
    }
    val finish = navigator.destination
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = { if (finish == null) onChooseFinish() else onChoose(finish to Navigator.PointKind.FINISH) },
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_route_finish), null, tint = palette.flagOfFinish) },
            label = { PointLabel(finish?.name, R.string.choose_destination) },
        )
    }
}

// A point without a name is told in the app's words.
@Composable
private fun PointLabel(name: String?, unnamed: Int) {
    if (name.isNullOrEmpty()) Marquee(stringResource(unnamed)) else Marquee(name)
}

@Composable
private fun Letter(letter: String, color: Color, textColor: Color = Color.White) {
    Box(modifier = Modifier.size(LETTER).background(color, CircleShape), contentAlignment = Alignment.Center) {
        Text(letter, style = MaterialTheme.typography.labelSmall, color = textColor)
    }
}

// A point of the route chosen in the overview: a stop earlier or later, or removed (the swipe actions on watchOS).
@Composable
private fun PointDialog(
    navigator: Navigator,
    choosing: Pair<Navigator.Point, Navigator.PointKind>?,
    onDismiss: () -> Unit,
) {
    val (point, kind) = choosing ?: (null to null)
    AnswerDialog(
        visible = choosing != null,
        question = { Marquee(point?.name.orEmpty()) },
        onDismiss = onDismiss,
        answer = {
            MainAnswer(R.string.delete, {
                when (kind) {
                    Navigator.PointKind.START -> navigator.setStart(null)
                    Navigator.PointKind.STOP -> point?.let(navigator::removeStop)
                    Navigator.PointKind.FINISH -> navigator.removeFinish()
                    null -> Unit
                }
                onDismiss()
            }, colors = removalButtonColors())
        },
    ) {
        if (kind == Navigator.PointKind.STOP && point != null) {
            answerRow(R.string.watch_stop_earlier) {
                navigator.moveStop(point, -1)
                onDismiss()
            }
            answerRow(R.string.watch_stop_later) {
                navigator.moveStop(point, 1)
                onDismiss()
            }
        }
    }
}

/**
 * The heights along the route, as ElevationView in the watchOS app: the difficulty, the length, the climb and the
 * descent; the line colored by how steep it is for the way of travel, the grade taken over a stretch around each
 * point; the lowest and the highest points; navigating, where the user is.
 */
@Composable
internal fun ElevationChart(elevation: Elevation, type: RouteType, passedMeters: Double? = null) {
    val colors = remember(elevation, type) { slopeColors(elevation, type) }
    val white = palette.primaryText
    Column(modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 4.dp)) {
        Row(Modifier.withinScreen(), Arrangement.spacedBy(6.dp), Alignment.CenterVertically) {
            DifficultyDot(elevation, type)
            val length =
                PlaceTexts.distance(elevation.length.toDouble()) + "  ↗ " + PlaceTexts.altitudeValue(elevation.ascent) +
                    "  ↘ " + PlaceTexts.altitudeValue(elevation.descent)
            Text(
                length,
                style = MaterialTheme.typography.bodyExtraSmall,
                modifier = Modifier.marquee().saidInWords(length),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        val heights = listOf(elevation.minAltitude, elevation.maxAltitude).map { it.toDouble() }
        val name = stringResource(R.string.watch_elevation)
        val told = chartInWords(name, ChartFigures(heights), LocalContext.current::getString, PlaceTexts::altitudeValue)
        Canvas(Modifier.fillMaxWidth().withinScreen().told(told).height(CHART_HEIGHT).padding(vertical = 4.dp)) {
            val length = elevation.length
            val low = elevation.altitudes.min()
            val span = max(elevation.altitudes.max() - low, MIN_SPAN)

            fun point(i: Int) = Offset(
                size.width * elevation.distances[i] / length,
                size.height * (1 - (elevation.altitudes[i] - low) / span),
            )
            if (length <= 0 || elevation.altitudes.size < 2) return@Canvas
            val area = Path().apply {
                moveTo(0f, size.height)
                for (i in elevation.altitudes.indices) lineTo(point(i).x, point(i).y)
                lineTo(size.width, size.height)
                close()
            }
            drawPath(area, white.copy(alpha = AREA_ALPHA))
            for (i in 1 until elevation.altitudes.size) {
                drawLine(colors[i], point(i - 1), point(i), strokeWidth = LINE_WIDTH.toPx())
            }
            passedMeters?.let {
                val passed = it.toFloat().coerceIn(0f, length)
                val y = size.height * (1 - (elevation.altitudeAt(passed) - low) / span)
                drawCircle(white, MARK_RADIUS.toPx(), Offset(size.width * passed / length, y))
            }
        }
        AltitudeRange(elevation)
    }
}

/** How hard a way with these heights is to walk or ride, from green through yellow to red. */
@Composable
internal fun DifficultyDot(elevation: Elevation, type: RouteType) {
    val grade =
        when (type) {
            RouteType.BICYCLE -> elevation.cyclingGrade
            else -> elevation.hikingGrade
        }
    if (grade > 0) Box(Modifier.size(GRADE_DOT).background(gradeColor(grade), CircleShape))
}

/** Of a grade from 1 easy to 5. */
internal fun gradeColor(grade: Int): Color = SLOPE_COLORS[grade.coerceIn(1, SLOPE_COLORS.size) - 1]

// The lowest and the highest points in one short line: the round screen is narrow under the chart, which tells them.
@Composable
private fun ColumnScope.AltitudeRange(elevation: Elevation) {
    val low = PlaceTexts.altitudeValue(elevation.minAltitude.toDouble())
    val high = PlaceTexts.altitudeValue(elevation.maxAltitude.toDouble())
    Text(
        "$low – $high",
        style = MaterialTheme.typography.bodyExtraSmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        modifier =
            Modifier
                .align(Alignment.CenterHorizontally)
                .withinScreen()
                .clearAndSetSemantics {},
        maxLines = 1,
    )
}

// Each point's color by the grade over a stretch around it (a 1/80 of the route, 50 m at least), as watchOS.
private fun slopeColors(elevation: Elevation, type: RouteType): List<Color> {
    val total = elevation.length
    if (total <= 0) return List(elevation.altitudes.size) { SLOPE_COLORS[0] }
    val half = max(total / SLOPE_STRETCHES, MIN_STRETCH_M)
    return elevation.distances.indices.map { i ->
        val distance = elevation.distances[i]
        val from = max(distance - half, 0f)
        val to = min(distance + half, total)
        val rise = elevation.altitudeAt(to) - elevation.altitudeAt(from)
        val grade = if (to > from) rise / (to - from) else 0f
        val slope = RouterNative.nativeSlopeGrade(type == RouteType.BICYCLE, grade.toDouble())
        SLOPE_COLORS[slope.coerceIn(1, SLOPE_COLORS.size) - 1]
    }
}

/**
 * The roads each way of travel avoids, as RouteOptionsScreen in the watchOS app: those its router supports, kept in
 * the core's settings; on foot and by bicycle, flat and paved ways preferred.
 */
@Composable
internal fun RouteOptionsScreen() {
    var changes by remember { mutableIntStateOf(0) }
    val roads =
        listOf(
            R.string.avoid_ferry,
            R.string.avoid_unpaved,
            R.string.avoid_steps,
            R.string.avoid_difficult_trails,
        )
    ListScreen(stringResource(R.string.driving_options_title)) {
        listOf(RouteType.PEDESTRIAN, RouteType.BICYCLE).forEach { type ->
            typeOptions(type, roads, changes) { changes++ }
        }
    }
}

// A way of travel's roads to avoid and, on foot and by bicycle, the ways preferred; `changes` redraws them.
private fun ListRows.typeOptions(type: RouteType, roads: List<Int>, changes: Int, onChange: () -> Unit) {
    row { modifier, transformation ->
        ListSubHeader(modifier = modifier, transformation = transformation) {
            Icon(painterResource(type.icon), contentDescription = null)
        }
    }
    val supported = RouterNative.nativeSupportedRoads(type.code)
    roads.forEachIndexed { bit, label ->
        if (supported and (1 shl bit) == 0) return@forEachIndexed
        toggle(label, changes >= 0 && RouterNative.nativeAvoidedRoads(type.code) and (1 shl bit) != 0) { avoid ->
            val avoided = RouterNative.nativeAvoidedRoads(type.code)
            RouterNative.nativeSetAvoidedRoads(type.code, avoided.withBit(1 shl bit, avoid))
            onChange()
        }
    }
    // Their routes weigh the climbs and the surfaces.
    for ((label, bit) in listOf(
        R.string.watch_prefer_flat to PREFER_FLAT,
        R.string.watch_prefer_paved to PREFER_PAVED,
    )) {
        toggle(label, changes >= 0 && RouterNative.nativePreferences(type.code) and bit != 0) { prefer ->
            val preferences = RouterNative.nativePreferences(type.code)
            RouterNative.nativeSetPreferences(type.code, preferences.withBit(bit, prefer))
            onChange()
        }
    }
}

private fun Int.withBit(bit: Int, set: Boolean) = if (set) this or bit else this and bit.inv()

/**
 * Instead of the route that needs them, as MissingMapsScreen in the watchOS app: the maps to download with their
 * sizes, all at once; the route is built when they are there.
 */
@Composable
internal fun MissingMapsScreen(state: AppState, onDone: () -> Unit) {
    val missing = state.navigator.missingMaps?.takeIf { it.blocksRoute }?.ids.orEmpty()
    // Closed when the maps are there and the route is built, as the watchOS sheet.
    LaunchedEffect(missing.isEmpty()) { if (missing.isEmpty()) onDone() }
    val needed = stringResource(R.string.routing_requires_all_map)
    val after = stringResource(R.string.watch_route_after_download)
    val downloadAll = stringResource(R.string.downloader_download_all_button)
    ListScreen(stringResource(R.string.watch_maps_needed)) {
        plain { PlainText(needed) }
        missingMapRows(state, missing)
        if (missing.size > 1) {
            row { modifier, transformation ->
                FilledTonalButton(
                    onClick = { missing.forEach(state.maps::download) },
                    modifier = modifier,
                    transformation = transformation,
                    icon = { Icon(painterResource(R.drawable.ic_download), contentDescription = null) },
                    label = { Marquee(downloadAll) },
                )
            }
        }
        plain { PlainText(after) }
    }
}

private const val SECONDS_PER_MINUTE = 60.0
private const val MS_PER_S = 1000.0
private const val PICKER_ALPHA = 0.08f
private const val SELECTED_ALPHA = 0.2f
private const val ACTION_ALPHA = 0.16f
private const val DISABLED_ALPHA = 0.4f
private const val AREA_ALPHA = 0.12f
private const val MIN_SPAN = 10f
private const val SLOPE_STRETCHES = 80f
private const val MIN_STRETCH_M = 50f
private const val PREFER_FLAT = 1
private const val PREFER_PAVED = 2

// A target of 48 dp on the smallest watch too (only walk, ride and the ruler are left).
private val TYPE_HEIGHT = 48.dp
private val TYPE_ICON = 20.dp
private val ACTIONS_PADDING = 12.dp
private val ACTION_CIRCLE = 36.dp
private val ACTION_CIRCLE_ICON = 18.dp
private val SPINNER = 24.dp
private val LETTER = 24.dp
private val GRADE_DOT = 8.dp
private val CHART_HEIGHT = 64.dp
private val LINE_WIDTH = 2.dp
private val MARK_RADIUS = 4.dp

// The watchOS system colors and the phone's route point colors.
private val STOP_ORANGE = Color(0xFFFF9800)

// ElevationView.slopeColors: green to red.
private val SLOPE_COLORS =
    listOf(Color(0xFF30D158), Color(0xFF99D933), Color(0xFFFFD60A), Color(0xFFFF9F0A), Color(0xFFFF453A))

// The way of travel's name, as watchOS's WatchRouteType.title.
internal val RouteType.title: Int
    get() =
        when (this) {
            RouteType.PEDESTRIAN -> R.string.routing_options_walking
            RouteType.BICYCLE -> R.string.routing_options_cycling
            RouteType.RULER -> R.string.ruler
        }
