package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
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
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.ButtonDefaults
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
import app.organicmaps.wear.route.follow

/**
 * A round trip where no trail fits, as LoopScreen in the watchOS app: on foot or by bicycle, about how long, how hard
 * and which way; the routes found from the user, else from the map's middle, back to it, to plan as any route.
 */
@Composable
internal fun LoopScreen(state: AppState, onPlanned: () -> Unit) {
    val context = LocalContext.current
    val trails = state.trails
    // The settings shown; the length kept may be ahead of them while its wheel turns.
    var asked by remember { mutableStateOf(LoopSettings.load(context)) }
    val show = { asked = LoopSettings.load(context) }
    val change = { step: LoopSettings.() -> LoopSettings ->
        LoopSettings.load(context).step().save(context)
        show()
    }
    // The crown turns the length's wheel, not the list; until the list is scrolled.
    val isWheelActive = remember { mutableStateOf(false) }
    DisposableEffect(Unit) { onDispose { trails.cancelLoops() } }
    val unit = if (state.settings.imperialUnits) MILE_M else KILOMETER_M
    val title = stringResource(R.string.watch_loop_title)
    // The results come below the button: shown, not left out of sight (the full run: it looked as if the button did
    // nothing).
    ListScreen(
        title,
        ListScroll(
            // The search too, told above the button.
            key = if (trails.loopProgress != null) true else trails.loops?.size,
            isCrownTaken = isWheelActive.value,
            onScroll = { isWheelActive.value = false },
        ),
        answer = { SearchAnswer(state, unit) },
        // The length is whole over the button.
        form = ListForm.TIGHT,
    ) {
        plain {
            TypeButtons(asked) { type ->
                change { by(type) }
                trails.forgetLoops()
            }
        }
        plain { LengthWheel(asked, unit, isWheelActive, show) }
        plain {
            val difficulty = stringResource(R.string.elevation_profile_difficulty)
            Stepper(difficulty, { "$difficulty ${gradeName(asked.harder(it).grade)}" }, { change { harder(it) } }) {
                GradeScale(asked.grade)
            }
        }
        plain {
            val title = stringResource(R.string.watch_loop_direction)
            Stepper(title, { title + " " + directionName(asked.turned(it).direction) }, { change { turned(it) } }) {
                Direction(asked.direction)
            }
        }
        trails.loopProgress?.let { progress ->
            scrollTarget()
            plain { SearchProgress(progress) }
        }
        foundLoops(state, title, onPlanned)
    }
}

// The length turned to is kept at once and shown at rest (WheelChoice).
@Composable
private fun LengthWheel(asked: LoopSettings, unit: Double, isActive: MutableState<Boolean>, onRest: () -> Unit) {
    val context = LocalContext.current
    val lengths = remember(asked.type) { asked.lengths }
    // Whole, without the "9.0" of a measured distance.
    val unitName = splitUnit(PlaceTexts.distance(lengths.last() * unit)).second
    val keep = { length: Int -> LoopSettings.load(context).copy(length = length).save(context) }
    val choice = WheelChoice(lengths, asked.length, { "$it $unitName" }, keep, onRest)
    WheelRow(stringResource(R.string.length), choice, isActive.value, { isActive.value = true }) {
        WheelNumber("$it $unitName")
    }
}

// Looks for them, or stops the search.
@Composable
private fun SearchAnswer(state: AppState, unit: Double) {
    val context = LocalContext.current
    val trails = state.trails
    if (trails.loopProgress != null) {
        MainAnswer(R.string.cancel, trails::cancelLoops, colors = ButtonDefaults.filledTonalButtonColors())
        return
    }
    MainAnswer(R.string.watch_loop_find, {
        val asked = LoopSettings.load(context)
        val (lat, lon) = state.model.myPosition() ?: (state.model.lat to state.model.lon)
        val bearing = asked.direction.takeIf { it >= 0 }?.let { it * EIGHTH_TURN }
        trails.findLoops(LoopRequest(asked.type, lat, lon, asked.length * unit, asked.grade, bearing))
    })
}

@Composable
private fun SearchProgress(progress: Double) {
    LinearProgressIndicator(
        progress = { progress.toFloat() },
        modifier =
            Modifier
                .toldProgress(R.string.watch_loop_title, progress.toFloat())
                .fillMaxWidth()
                .padding(horizontal = 14.dp, vertical = 8.dp),
    )
}

private fun ListRows.foundLoops(state: AppState, title: String, onPlanned: () -> Unit) {
    val trails = state.trails
    val loops = trails.loops ?: return
    // How many were found.
    section("$title • ${loops.size}")
    scrollTarget()
    if (loops.isEmpty()) plain { NotFound() }
    loops.forEach { loop ->
        val isChosen = loop == trails.chosenLoop
        // Back in the list, to the one looked at.
        if (isChosen) scrollTarget()
        loopRow(loop, isChosen) {
            trails.loopRequest?.let { state.navigator.follow(loop, it, title) }
            // Its card is the one on the map.
            state.dropShown()
            state.clearSelection()
            onPlanned()
        }
    }
}

private fun ListRows.loopRow(loop: Loop, isChosen: Boolean, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier.semantics { selected = isChosen },
            transformation = transformation,
            icon = {
                // Where it goes from the start, the white dot.
                Outline(listOf(loop.outline), gradeColor(loop.grade), Modifier.size(SHAPE), hasStart = true)
            },
            label = { Marquee(PlaceTexts.distance(loop.meters) + "  ↗ " + PlaceTexts.altitudeValue(loop.ascent)) },
            // The place it goes round tells it apart from the others (the core's rule, the same as on watchOS).
            secondaryLabel =
                WearMapNative.nativeLoopPlace(loop.names.toTypedArray()).takeIf { it.isNotEmpty() || isChosen }?.let {
                    { LoopPlace(it, isChosen) }
                },
        )
    }
}

// The mark of the chosen one is here: the numbers over it stay whole.
@Composable
private fun LoopPlace(name: String, isChosen: Boolean) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Marquee(name, Modifier.weight(1f))
        if (isChosen) Icon(painterResource(R.drawable.ic_check), null, Modifier.size(CHOSEN), tint = palette.good)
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
private fun TypeButtons(asked: LoopSettings, onChoose: (RouteType) -> Unit) {
    InDensity(LocalDensity.current, wanted = PRESSED) {
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            for (type in listOf(RouteType.PEDESTRIAN, RouteType.BICYCLE)) {
                TypeButton(type, asked, Modifier.weight(1f)) { onChoose(type) }
            }
        }
    }
}

@Composable
private fun TypeButton(type: RouteType, asked: LoopSettings, modifier: Modifier, onClick: () -> Unit) {
    val isChosen = type == asked.type
    FilledTonalIconButton(
        onClick = onClick,
        modifier = modifier.semantics { selected = isChosen },
        colors =
            if (isChosen) {
                IconButtonDefaults.filledTonalIconButtonColors(
                    containerColor = palette.primaryText,
                    contentColor = palette.panel,
                )
            } else {
                IconButtonDefaults.filledTonalIconButtonColors()
            },
    ) { Icon(painterResource(type.icon), contentDescription = stringResource(type.title)) }
}

// A title over a value between a minus and a plus, told by what they lead to, as the arrows between the trails.
@Composable
private fun Stepper(
    title: String,
    after: @Composable (Int) -> String,
    onStep: (Int) -> Unit,
    value: @Composable () -> Unit,
) {
    Column(modifier = Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
        Marquee(
            title,
            style = MaterialTheme.typography.bodyExtraSmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        InDensity(LocalDensity.current, wanted = PRESSED) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                FilledTonalIconButton(onClick = { onStep(-1) }, modifier = Modifier.size(STEP)) {
                    Icon(painterResource(R.drawable.ic_minus), contentDescription = after(-1))
                }
                Box(modifier = Modifier.weight(1f), contentAlignment = Alignment.Center) { value() }
                FilledTonalIconButton(onClick = { onStep(1) }, modifier = Modifier.size(STEP)) {
                    Icon(painterResource(R.drawable.ic_plus), contentDescription = after(1))
                }
            }
        }
    }
}

@Composable
private fun gradeName(grade: Int): String = stringResource(GRADES[grade])

@Composable
private fun directionName(direction: Int): String =
    stringResource(if (direction < 0) R.string.watch_direction_any else DIRECTIONS[direction])

// Five bars rising from easy to very hard, lit up to the grade, its name only told; none for any difficulty.
@Composable
private fun GradeScale(grade: Int) {
    val name = gradeName(grade)
    Row(
        modifier = Modifier.semantics { contentDescription = name },
        verticalAlignment = Alignment.Bottom,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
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
            directionName(direction),
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
        )
    }
}

private const val MILE_M = 1609.344
private const val KILOMETER_M = 1000.0
private const val EIGHTH_TURN = 45.0
private val STEP = 40.dp

// Of a button drawn at 0.8 of its size near the round rim (withinScreen), still a finger's 48 dp.
private val PRESSED = 60.dp
private val SHAPE = 32.dp
private val CHOSEN = 16.dp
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

/** The whole names of the sides, the north first, then clockwise. */
internal val DIRECTIONS =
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
