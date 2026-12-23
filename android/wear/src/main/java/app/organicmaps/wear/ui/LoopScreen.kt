package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.FilledTonalIconButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.IconButtonDefaults
import androidx.wear.compose.material3.LinearProgressIndicator
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.Loop
import app.organicmaps.wear.route.LoopRequest
import app.organicmaps.wear.route.LoopSettings
import app.organicmaps.wear.route.RouteType

private enum class LoopWheel { LENGTH, GRADE, DIRECTION }

/**
 * A round trip where no trail fits, as LoopScreen in the watchOS app: on foot or by bicycle, about how long, how hard
 * and which way; the routes found from the user, else from the map's middle, back to it, to plan as any route.
 */
@Composable
internal fun LoopScreen(state: AppState, onPlanned: () -> Unit) {
    val context = LocalContext.current
    val trails = state.trails
    // The settings shown; those kept may be ahead of them while a wheel turns.
    var asked by remember { mutableStateOf(LoopSettings.load(context)) }
    val show = { asked = LoopSettings.load(context) }
    val change = { new: LoopSettings ->
        new.save(context)
        show()
    }
    // Which wheel the crown turns; none while the list is scrolled.
    val active = remember { mutableStateOf<LoopWheel?>(null) }
    DisposableEffect(Unit) { onDispose { trails.cancelLoops() } }
    val unit = if (state.settings.imperialUnits) MILE_M else KILOMETER_M
    val title = stringResource(R.string.watch_loop_title)
    // The results come below the button: shown, not left out of sight (the full run: it looked as if the button did
    // nothing).
    ListScreen(
        title,
        scrollKey = trails.loops?.size,
        onScroll = { active.value = null },
        isCrownTaken = active.value != null,
    ) {
        plain {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                TypeButton(RouteType.PEDESTRIAN, asked, Modifier.weight(1f)) {
                    change(it)
                    trails.forgetLoops()
                }
                TypeButton(RouteType.BICYCLE, asked, Modifier.weight(1f)) {
                    change(it)
                    trails.forgetLoops()
                }
            }
        }
        wheels(asked, unit, active, show)
        search(state, unit)
        trails.loops?.let { loops ->
            scrollTarget()
            // How many were found.
            section("$title · ${loops.size}")
            if (loops.isEmpty()) plain { NotFound() }
            loops.forEach { loop ->
                loopRow(loop) {
                    trails.loopRequest?.let { state.navigator.follow(loop, it, title) }
                    onPlanned()
                }
            }
        }
    }
}

private fun ListRows.wheels(asked: LoopSettings, unit: Double, active: MutableState<LoopWheel?>, onRest: () -> Unit) {
    plain {
        val lengths = remember(asked.type) { asked.lengths }
        // Whole, without the "9.0" of a measured distance.
        val unitName = splitUnit(PlaceTexts.distance(lengths.last() * unit)).second
        val keep = kept { copy(length = it) }
        val choice = WheelChoice(lengths, asked.length, { "$it $unitName" }, keep, onRest)
        LoopWheelRow(LoopWheel.LENGTH, stringResource(R.string.length), choice, active) {
            WheelNumber("$it $unitName")
        }
    }
    plain {
        val names = GRADES.map { stringResource(it) }
        val title = stringResource(R.string.elevation_profile_difficulty) + " • " + names[asked.grade]
        val keep = kept { copy(grade = it) }
        val choice = WheelChoice(LoopSettings.GRADES, asked.grade, names::get, keep, onRest)
        LoopWheelRow(LoopWheel.GRADE, title, choice, active) { GradeScale(it) }
    }
    plain {
        val names = LoopSettings.DIRECTIONS.associateWith { stringResource(directionName(it)) }
        val title = stringResource(R.string.watch_loop_direction)
        val keep = kept { copy(direction = it) }
        val choice = WheelChoice(LoopSettings.DIRECTIONS, asked.direction, names::getValue, keep, onRest)
        LoopWheelRow(LoopWheel.DIRECTION, title, choice, active) { Direction(it) }
    }
}

// Keeps what a wheel is turned to.
@Composable
private fun kept(change: LoopSettings.(Int) -> LoopSettings): (Int) -> Unit {
    val context = LocalContext.current
    return { LoopSettings.load(context).change(it).save(context) }
}

@Composable
private fun LoopWheelRow(
    wheel: LoopWheel,
    title: String,
    choice: WheelChoice<Int>,
    active: MutableState<LoopWheel?>,
    option: @Composable (Int) -> Unit,
) = WheelRow(title, choice, active.value == wheel, { active.value = wheel }, option)

// Looks for them, or tells how far the search is and stops it.
private fun ListRows.search(state: AppState, unit: Double) {
    val trails = state.trails
    val progress = trails.loopProgress
    if (progress == null) {
        row { modifier, transformation ->
            val context = LocalContext.current
            Button(
                onClick = {
                    val asked = LoopSettings.load(context)
                    val (lat, lon) = state.model.myPosition() ?: (state.model.lat to state.model.lon)
                    val bearing = asked.direction.takeIf { it >= 0 }?.let { it * EIGHTH_TURN }
                    trails.findLoops(LoopRequest(asked.type, lat, lon, asked.length * unit, asked.grade, bearing))
                },
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_search), contentDescription = null) },
                label = { Marquee(stringResource(R.string.watch_loop_find)) },
            )
        }
        return
    }
    plain {
        LinearProgressIndicator(
            progress = { progress.toFloat() },
            modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 8.dp),
        )
    }
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = trails::cancelLoops,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(R.string.cancel)) },
        )
    }
}

private fun ListRows.loopRow(loop: Loop, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = {
                // Where it goes from the start, the white dot.
                Outline(listOf(loop.outline), gradeColor(loop.grade), Modifier.size(SHAPE), hasStart = true)
            },
            label = { Marquee(PlaceTexts.distance(loop.meters) + "  ↗ " + PlaceTexts.altitudeValue(loop.ascent)) },
            // The place it goes round tells it apart from the others (the core's rule, the same as on watchOS).
            secondaryLabel =
                WearMapNative.nativeLoopPlace(loop.names.toTypedArray()).takeIf { it.isNotEmpty() }?.let {
                    { Marquee(it) }
                },
        )
    }
}

@Composable
private fun NotFound() {
    Text(
        stringResource(R.string.watch_loop_not_found),
        style = MaterialTheme.typography.bodySmall,
        textAlign = TextAlign.Center,
        modifier = Modifier.padding(horizontal = 14.dp),
    )
}

@Composable
private fun TypeButton(type: RouteType, asked: LoopSettings, modifier: Modifier, onChange: (LoopSettings) -> Unit) {
    val isChosen = type == asked.type
    FilledTonalIconButton(
        onClick = { onChange(asked.by(type)) },
        modifier = modifier,
        colors =
            if (isChosen) {
                IconButtonDefaults.filledTonalIconButtonColors(
                    containerColor = palette.primaryText,
                    contentColor = palette.panel,
                )
            } else {
                IconButtonDefaults.filledTonalIconButtonColors()
            },
    ) { Icon(painterResource(type.icon), contentDescription = null) }
}

private fun directionName(direction: Int): Int =
    if (direction < 0) R.string.watch_direction_any else DIRECTIONS[direction]

// Five bars rising from easy to very hard, lit up to the grade; none for any difficulty.
@Composable
private fun GradeScale(grade: Int) {
    Row(verticalAlignment = Alignment.Bottom, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (bar in 1..LoopSettings.HARDEST) {
            val color = if (bar <= grade) gradeColor(bar) else palette.primaryText.copy(alpha = 0.2f)
            Box(Modifier.width(8.dp).height((6 + bar * 5).dp).background(color, RoundedCornerShape(2.dp)))
        }
    }
}

@Composable
private fun Direction(direction: Int) {
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        if (direction >= 0) {
            Icon(
                painterResource(R.drawable.ic_way_arrow),
                contentDescription = null,
                modifier = Modifier.size(ARROW).rotate((direction * EIGHTH_TURN).toFloat()),
            )
        }
        Text(
            stringResource(directionName(direction)),
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
        )
    }
}

private const val MILE_M = 1609.344
private const val KILOMETER_M = 1000.0
private const val EIGHTH_TURN = 45.0
private val SHAPE = 32.dp
private val ARROW = 18.dp
private val GRADES =
    listOf(
        R.string.watch_loop_grade_auto,
        R.string.watch_loop_grade_1,
        R.string.watch_loop_grade_2,
        R.string.watch_loop_grade_3,
        R.string.watch_loop_grade_4,
        R.string.watch_loop_grade_5,
    )
private val DIRECTIONS =
    listOf(
        R.string.watch_direction_n,
        R.string.watch_direction_ne,
        R.string.watch_direction_e,
        R.string.watch_direction_se,
        R.string.watch_direction_s,
        R.string.watch_direction_sw,
        R.string.watch_direction_w,
        R.string.watch_direction_nw,
    )
