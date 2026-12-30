package app.organicmaps.wear.ui

import android.location.Location
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LifecycleEventEffect
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LinearProgressIndicator
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.Loop
import app.organicmaps.wear.route.LoopEnds
import app.organicmaps.wear.route.LoopSettings
import app.organicmaps.wear.route.RouteEnd
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.follow
import app.organicmaps.wear.route.loopEnds
import app.organicmaps.wear.route.wantedEnd

/**
 * A round trip where no trail fits, as LoopScreen in the watchOS app: the way of travel, about how long, what is wished
 * of it and where it starts; the routes found back to the start, to plan as any route.
 */
@Composable
internal fun LoopScreen(state: AppState, links: LoopLinks) {
    val context = LocalContext.current
    val trails = state.trails
    val ends = state.navigator.loopEnds
    // The settings shown; the length kept may be ahead of them while its wheel turns.
    var asked by remember { mutableStateOf(LoopSettings.load(context)) }
    val show = { asked = LoopSettings.load(context) }
    // The crown turns the length's wheel, not the list; until the list is scrolled.
    val isWheelActive = remember { mutableStateOf(false) }
    val search = rememberSearch(state)
    val title = stringResource(R.string.watch_loop_title)
    ListScreen(
        if (search.isWaitingForUser) stringResource(R.string.watch_waiting_for_gps) else title,
        // The results come below the settings: shown, not left out of sight (the full run: it looked as if the button
        // did nothing).
        ListScroll(resultsKey(trails), isCrownTaken = isWheelActive.value, onScroll = { isWheelActive.value = false }),
        // The buttons are whole on the smallest screen.
        form = ListForm.TIGHT,
    ) {
        plain {
            TypePicker(listOf(RouteType.PEDESTRIAN, RouteType.BICYCLE), asked.type) { type ->
                LoopSettings.load(context).by(type).save(context)
                show()
                trails.forgetLoops()
            }
        }
        plain { LengthWheel(asked, state.settings.imperialUnits, isWheelActive, show) }
        lines {
            if (search.isOn) SearchProgress(trails.loopProgress, search::stop) else Wishes(asked, ends, search, links)
        }
        for (wish in LoopWish.entries) {
            val choice = wish.chosen(asked, ends)
            wishRow(wish.title, { choice.value(ends) }, choice.sign()) { links.wish(wish) }
        }
        val start = ends.start
        val startSign = WishSign(if (start == null) R.drawable.ic_my_location else R.drawable.ic_place, start != null)
        wishRow(
            R.string.watch_start_point,
            { start?.nameOfPlace() ?: stringResource(R.string.p2p_your_location) },
            startSign,
            links.start,
        )
        foundLoops(state, title, links.planned)
    }
    StartQuestion(state, search, links.map)
}

// As long as its screen is there: left, a search is stopped.
@Composable
private fun rememberSearch(state: AppState): LoopSearch {
    val context = LocalContext.current
    val search = remember { LoopSearch(state, context) }
    val navigator = state.navigator
    LifecycleEventEffect(Lifecycle.Event.ON_RESUME) {
        // Back from the map or its lists with nothing taken.
        navigator.wantedEnd = null
        // Those found from another start or towards another point.
        if (state.trails.loops != null &&
            state.trails.loopRequest?.ends != navigator.loopEnds
        ) {
            state.trails.forgetLoops()
        }
    }
    DisposableEffect(Unit) {
        val onMove = { _: Location -> search.userMoved() }
        state.model.locationListeners += onMove
        onDispose {
            state.model.locationListeners -= onMove
            search.stop()
        }
    }
    return search
}

// Changes as the results come, to scroll to them; at the opening only for the one looked at before, once.
@Composable
private fun resultsKey(trails: TrailsState): Any? {
    val opened = remember { trails.loops }
    var isShown by rememberSaveable { mutableStateOf(false) }
    val isFirst = remember { !isShown }
    LaunchedEffect(Unit) { isShown = true }
    if (trails.loops !== opened) return trails.loops
    return trails.chosenLoop.takeIf { isFirst && it != null }
}

// The length turned to is kept at once and shown at rest (WheelChoice).
@Composable
private fun LengthWheel(asked: LoopSettings, isImperial: Boolean, isActive: MutableState<Boolean>, onRest: () -> Unit) {
    val context = LocalContext.current
    val lengths = remember(asked.type) { asked.lengths }
    val unitName = stringResource(if (isImperial) R.string.mi else R.string.km)
    val keep = { length: Int -> LoopSettings.load(context).copy(length = length).save(context) }
    val choice = WheelChoice(lengths, asked.length, { "$it $unitName" }, keep, onRest)
    WheelRow(stringResource(R.string.length), choice, isActive.value, { isActive.value = true }) {
        WheelNumber("$it $unitName")
    }
}

// What is wished, each by its sign, and Find.
@Composable
private fun Wishes(asked: LoopSettings, ends: LoopEnds, search: LoopSearch, links: LoopLinks) {
    LowCircles {
        for (wish in LoopWish.entries) {
            val choice = wish.chosen(asked, ends)
            val look = RoundLook(sign = CircleSign(choice.value(ends), !choice.isAny, choice.degrees))
            ActionCircle(choice.wishIcon, stringResource(wish.title), look, target = ACTION_CIRCLE) {
                links.wish(wish)
            }
        }
        val find = stringResource(R.string.watch_loop_find)
        val look = RoundLook(rememberMainAction(R.string.watch_loop_find, search::find), RoundLook.Fill.GOOD)
        ActionCircle(R.drawable.ic_search, find, look, target = ACTION_CIRCLE, onClick = search::find)
    }
}

// In the place of the wishes: the share done, null while the position is waited for, and Cancel.
@Composable
private fun SearchProgress(progress: Double?, onCancel: () -> Unit) {
    LowCircles {
        // As wide as the wishes: Cancel is where Find was.
        Box(Modifier.weight(WISHES).padding(horizontal = 8.dp), Alignment.Center) {
            if (progress == null) {
                Waiting(Modifier.size(WAITING))
            } else {
                LinearProgressIndicator(
                    progress = { progress.toFloat() },
                    modifier =
                        Modifier
                            .toldProgress(R.string.watch_loop_title, progress.toFloat())
                            .fillMaxWidth(),
                )
            }
        }
        ActionCircle(R.drawable.ic_close, stringResource(R.string.cancel), target = ACTION_CIRCLE, onClick = onCancel)
    }
}

private class WishSign(val icon: Int, val isChosen: Boolean, val degrees: Float = 0f)

private fun LoopChoice.sign() = WishSign(wishIcon, !isAny, degrees)

// The same in words.
private fun ListRows.wishRow(title: Int, value: @Composable () -> String, sign: WishSign, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = {
                val tint = if (sign.isChosen) palette.action else MaterialTheme.colorScheme.onSurfaceVariant
                Icon(painterResource(sign.icon), null, Modifier.rotate(sign.degrees), tint)
            },
            label = { Marquee(stringResource(title)) },
            secondaryLabel = { Marquee(value()) },
        )
    }
}

// From the user whose position is not known: a start on the map, or the wait.
@Composable
private fun StartQuestion(state: AppState, search: LoopSearch, map: () -> Unit) {
    AnswerDialog(
        R.string.watch_no_location.takeIf { search.isAskingForStart },
        question = { QuestionText(stringResource(it)) },
        onDismiss = { search.isAskingForStart = false },
        answer = { MainAnswer(R.string.watch_wait_for_gps, search::waitForUser) },
    ) {
        answerRow(R.string.choose_on_map) {
            search.isAskingForStart = false
            state.navigator.wantedEnd = RouteEnd.LOOP_START
            map()
        }
    }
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

private val SHAPE = 32.dp
private val CHOSEN = 16.dp
private val WAITING = 24.dp
private const val WISHES = 3f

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
