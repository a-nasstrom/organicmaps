package app.organicmaps.wear.ui

import android.content.Context
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.core.content.edit
import androidx.wear.compose.foundation.LocalReduceMotion
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.asin
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

/** One button of a [SpeedDial]: [icon] and [label] are resources. */
internal class SpeedDialAction(
    val id: Int,
    val icon: Int,
    val label: Int,
    val tint: Color,
    /** The gesture of the main action runs it while the dial is open. */
    val isMain: Boolean = false,
    val perform: () -> Unit,
)

/**
 * A dial of [actions]: what words of it were seen is kept under its [name], [label] tells it to a screen reader; [look]
 * is null for the usual one.
 */
internal class SpeedDialContent(
    val name: String,
    val label: Int,
    val actions: List<SpeedDialAction>,
    val look: DialLook? = null,
)

/**
 * [opener] is the main button's icon while the dial is folded, [disc] what is drawn of a button. A dial that
 * [staysOpen] folds by its main button only: its actions are done again and again, and the map beside them is neither
 * dimmed nor covered, a finger moves it as usual. It has no words and no gesture of a main action.
 */
internal class DialLook(
    val opener: Int,
    val disc: Dp,
    val icon: Dp,
    val colors: DiscColors,
    val target: Shape = RectangleShape,
    val staysOpen: Boolean = false,
)

/** [main] is the surface of the main button. */
internal class DiscColors(val surface: Color, val edge: Color, val main: Color = surface)

/**
 * One round button at the bottom of the map which opens others out of itself along the rim, as SpeedDial in the watchOS
 * app: each acts at once and folds the dial, so do the main button, a cross then, and a tap beside them. A single
 * action needs no opening: the main button is it. The buttons are icons only, for the map under them; their words are
 * beside them the first times one is shown.
 */
@Composable
internal fun BoxScope.SpeedDial(content: SpeedDialContent, screen: Dp, isOpen: Boolean, onOpen: (Boolean) -> Unit) {
    val density = watchDensity()
    val diameter = with(LocalDensity.current) { screen.toPx() } / density.density
    val count = content.actions.size
    val isRound = LocalConfiguration.current.isScreenRound
    val places = remember(diameter, count, isRound) { SpeedDialPlaces(diameter, count, isRound) }
    InDensity(density) { Dial(content, places, isOpen, onOpen) }
}

/** At the [places], in the watch's own dp. */
@Composable
internal fun BoxScope.Dial(content: SpeedDialContent, places: DialPlaces, isOpen: Boolean, onOpen: (Boolean) -> Unit) {
    val actions = content.actions
    val look = content.look ?: usualLook()
    val reducesMotion = LocalReduceMotion.current
    val millis = if (reducesMotion) FADE_MS else OPEN_MS
    val progress =
        animateFloatAsState(if (isOpen) 1f else 0f, tween(millis, easing = FastOutSlowInEasing), label = "dial")
    if (isOpen || progress.value > 0) {
        val motion = remember(places, reducesMotion) { DialMotion(places.main, progress, isStill = reducesMotion) }
        if (!look.staysOpen) Scrim(progress) { onOpen(false) }
        DialActions(content, look, places, motion) { if (!look.staysOpen) onOpen(false) }
    }
    val single = actions.singleOrNull()
    if (single != null) {
        // At once: not a removal by the gesture.
        val main = if (single.isMain) rememberMainAction(single.label, single.perform) else null
        Disc(single.face(look, places.main), look, at(places.main).overMap(), main, single.perform)
    } else {
        val main = if (isOpen || look.staysOpen) null else rememberMainAction(content.label) { onOpen(true) }
        val face =
            DiscFace(
                if (isOpen) R.drawable.ic_close else look.opener,
                if (isOpen) R.string.close else content.label,
                tint = palette.primaryText,
                surface = look.colors.main,
                shift = places.main.shift,
            )
        Disc(face, look, at(places.main).overMap(), main) { onOpen(!isOpen) }
    }
}

@Composable
private fun BoxScope.DialActions(
    content: SpeedDialContent,
    look: DialLook,
    places: DialPlaces,
    motion: DialMotion,
    onAction: () -> Unit,
) {
    val context = LocalContext.current
    val hasWords = remember { !look.staysOpen && showsWords(context, content.name, content.actions) }
    content.actions.zip(places.actions).forEach { (action, place) ->
        val perform = {
            onAction()
            action.perform()
        }
        val main = if (action.isMain) rememberMainAction(action.label, perform) else null
        Disc(action.face(look, place), look, at(place).then(motion.to(place)), main, perform)
        place.word?.takeIf { hasWords }?.let { DialWord(action, it, motion.to(place), perform) }
    }
}

@Composable
private fun usualLook() = DialLook(
    opener = R.drawable.ic_more,
    disc = DISC,
    icon = ICON,
    colors = DiscColors(palette.panel, palette.primaryText.copy(alpha = EDGE_ALPHA), main = palette.action),
)

// Under the buttons: the map is dimmed, and a tap there folds the dial.
@Composable
private fun Scrim(progress: State<Float>, onTap: () -> Unit) = Box(
    Modifier
        .fillMaxSize()
        .graphicsLayer { alpha = progress.value }
        .background(palette.panel.copy(alpha = SCRIM_ALPHA))
        .pointerInput(Unit) { detectTapGestures { onTap() } },
)

// Placed from the middle of the screen, as the dial's places are.
private fun BoxScope.at(place: SpeedDialPlaces.Place) = Modifier.align(Alignment.Center).offset(place.x.dp, place.y.dp)

// Out of the main button, or, still, fading in at the button's place.
private class DialMotion(
    private val from: SpeedDialPlaces.Place,
    private val progress: State<Float>,
    private val isStill: Boolean,
) {
    fun to(place: SpeedDialPlaces.Place) = Modifier
        .offset {
            val left = if (isStill) 0f else 1 - progress.value
            IntOffset(((from.x - place.x) * left).dp.roundToPx(), ((from.y - place.y) * left).dp.roundToPx())
        }.graphicsLayer { alpha = progress.value }
}

@Composable
private fun BoxScope.DialWord(
    action: SpeedDialAction,
    word: SpeedDialPlaces.Word,
    motion: Modifier,
    onClick: () -> Unit,
) {
    Box(
        Modifier
            .align(Alignment.Center)
            .offset((word.right - word.width / 2).dp, (word.bottom - TARGET.value / 2).dp)
            .size(word.width.dp, TARGET)
            .then(motion),
        contentAlignment = Alignment.BottomEnd,
    ) {
        Text(
            stringResource(action.label),
            style = MaterialTheme.typography.labelSmall,
            color = palette.primaryText,
            textAlign = TextAlign.End,
            maxLines = word.lines,
            overflow = TextOverflow.Ellipsis,
            modifier =
                Modifier
                    .background(palette.panel, RoundedCornerShape(WORD_CORNER))
                    .pointerInput(onClick) { detectTapGestures { onClick() } }
                    .padding(horizontal = 7.dp, vertical = 3.dp)
                    // The button tells it.
                    .clearAndSetSemantics {},
        )
    }
}

private class DiscFace(
    val icon: Int,
    val label: Int,
    val tint: Color,
    val surface: Color,
    val shift: DpOffset = DpOffset.Zero,
)

private fun SpeedDialAction.face(look: DialLook, place: SpeedDialPlaces.Place) =
    DiscFace(icon, label, tint, look.colors.surface, place.shift)

// In what a finger needs.
@Composable
private fun Disc(face: DiscFace, look: DialLook, modifier: Modifier, main: MainAction?, onClick: () -> Unit) {
    val description = stringResource(face.label)
    Box(
        modifier =
            modifier
                .size(TARGET)
                .clip(look.target)
                .then(main?.modifier ?: Modifier)
                .semantics { contentDescription = description }
                .clickable(interactionSource = null, indication = null, role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Box(
            Modifier
                .offset(face.shift.x, face.shift.y)
                .size(look.disc)
                .background(face.surface, CircleShape)
                .border(1.dp, look.colors.edge, CircleShape),
            contentAlignment = Alignment.Center,
        ) {
            val icon =
                @Composable {
                    Icon(
                        painterResource(face.icon),
                        contentDescription = null,
                        tint = face.tint,
                        modifier = Modifier.size(look.icon),
                    )
                }
            if (main == null) icon() else main.Hint(icon)
        }
    }
}

// Counted for each action: another state brings new ones. All are shown for one of them: alone it would seem another
// button's.
private fun showsWords(context: Context, name: String, actions: List<SpeedDialAction>): Boolean {
    val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
    val counts = actions.associate { "$name.${it.id}" to prefs.getInt("$name.${it.id}", 0) }
    if (counts.values.all { it >= WORDED_OPENINGS }) return false
    prefs.edit { counts.forEach { (key, count) -> putInt(key, count + 1) } }
    return true
}

/** Where the buttons of a dial are, in dp from the middle of the screen. */
internal interface DialPlaces {
    val main: SpeedDialPlaces.Place
    val actions: List<SpeedDialPlaces.Place>
}

/**
 * Where the buttons of a [SpeedDial] are, in dp from the middle of a screen [diameter] wide: the main one at the
 * bottom, the actions from it up along the right rim, the first at the top. On a square screen the rim is its corner
 * and side, so that the three actions of an outing keep to the map beside the panel. What would come to the clock goes
 * to the other side of the main button (the fourth on 192 dp, and on 180 dp square). Each is [TARGET] wide, whole on
 * the screen.
 */
internal class SpeedDialPlaces(diameter: Float, count: Int, private val isRound: Boolean = true) : DialPlaces {
    /** What is drawn may be off the target's middle. */
    class Place(
        val x: Float,
        val y: Float,
        val word: Word? = null,
        private val shiftX: Float = 0f,
        private val shiftY: Float = 0f,
    ) {
        val shift get() = DpOffset(shiftX.dp, shiftY.dp)
    }

    /** The room for an action's word, from the rim to its button; it grows up from [bottom]. */
    class Word(val right: Float, val bottom: Float, val width: Float, val lines: Int)

    private val radius = diameter / 2
    private val center = radius - TARGET.value / 2

    // The next target touches the one before it.
    private val step = 2 * asin(TARGET.value / 2 / center)

    override val main = Place(0f, center)
    override val actions: List<Place>

    init {
        val beside = min(count, room())
        val others = List(count - beside) { onRim(it).let { (x, y) -> Place(-x, y) } }
        // From the main button up: each word beside its button, but over the one before and what is at the left.
        var highest = (others + main).minOf { it.y } - DISC.value / 2 - 1
        val upward =
            List(beside) { i ->
                val (x, y) = onRim(i)
                val word = word(x - TARGET.value / 2, min(y + LINE / 2, highest), lines = if (i == 0) 1 else 2)
                highest = word.bottom - LINE - 1
                Place(x, y, word)
            }
        actions = upward.reversed() + others
    }

    // How many actions there are under the clock.
    private fun room() = if (isRound) (MAX_ANGLE / step).toInt() else ((2 * radius - CLOCK) / TARGET.value).toInt()

    // The middle of the action [i] from the main button up along the right rim.
    private fun onRim(i: Int): Pair<Float, Float> = if (isRound) {
        center * sin(step * (i + 1)) to center * cos(step * (i + 1))
    } else {
        center to center - TARGET.value * i
    }

    private fun word(right: Float, bottom: Float, lines: Int): Word {
        val edge = max(abs(bottom), abs(bottom - LINE * lines))
        val left = if (isRound) sqrt(radius * radius - edge * edge) else radius
        return Word(right, bottom, right + left - WORD_GAP, lines)
    }
}

// Not nearer to the top: the clock is there.
private const val MAX_ANGLE = (120 * PI / 180).toFloat()

// Its height on a square screen.
private const val CLOCK = 28f

// A word's line with its background.
private const val LINE = 23f
private const val WORD_GAP = 4f
private val WORD_CORNER = 12.dp
private val TARGET = 48.dp
private val DISC = 42.dp
private val ICON = 22.dp
private const val SCRIM_ALPHA = 0.3f
private const val EDGE_ALPHA = 0.3f
internal const val OPEN_MS = 250
private const val FADE_MS = 150
private const val PREFS = "speed_dial"
private const val WORDED_OPENINGS = 3
