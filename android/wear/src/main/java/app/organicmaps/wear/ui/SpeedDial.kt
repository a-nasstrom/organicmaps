package app.organicmaps.wear.ui

import android.content.Context
import android.util.DisplayMetrics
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
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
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
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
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

/** A dial of [actions]: what words of it were seen is kept under its [name], [label] tells it to a screen reader. */
internal class SpeedDialContent(val name: String, val label: Int, val actions: List<SpeedDialAction>)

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
    CompositionLocalProvider(LocalDensity provides density) { Dial(content, diameter, isOpen, onOpen) }
}

@Composable
private fun BoxScope.Dial(content: SpeedDialContent, diameter: Float, isOpen: Boolean, onOpen: (Boolean) -> Unit) {
    val actions = content.actions
    val places = remember(diameter, actions.size) { SpeedDialPlaces(diameter, actions.size) }
    val reducesMotion = LocalReduceMotion.current
    val millis = if (reducesMotion) FADE_MS else OPEN_MS
    val progress =
        animateFloatAsState(if (isOpen) 1f else 0f, tween(millis, easing = FastOutSlowInEasing), label = "dial")
    if (isOpen || progress.value > 0) {
        // Under the buttons: the map is dimmed, and a tap there folds the dial.
        Box(
            Modifier
                .fillMaxSize()
                .graphicsLayer { alpha = progress.value }
                .background(palette.panel.copy(alpha = SCRIM_ALPHA))
                .pointerInput(Unit) { detectTapGestures { onOpen(false) } },
        )
        val context = LocalContext.current
        val motion = remember(places, reducesMotion) { DialMotion(places.main, progress, isStill = reducesMotion) }
        val hasWords = remember { showsWords(context, content.name, actions) }
        actions.zip(places.actions).forEach { (action, place) ->
            DialAction(action, place, motion, hasWords) {
                onOpen(false)
                action.perform()
            }
        }
    }
    val single = actions.singleOrNull()
    if (single != null) {
        // At once: not a removal by the gesture.
        val main = if (single.isMain) rememberMainAction(single.label, single.perform) else null
        Disc(single.look(), at(places.main).overMap(), main, single.perform)
    } else {
        val main = if (isOpen) null else rememberMainAction(content.label) { onOpen(true) }
        val look =
            DiscLook(
                if (isOpen) R.drawable.ic_close else R.drawable.ic_more,
                if (isOpen) R.string.close else content.label,
                tint = palette.primaryText,
                surface = palette.action,
            )
        Disc(look, at(places.main).overMap(), main) { onOpen(!isOpen) }
    }
}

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
private fun BoxScope.DialAction(
    action: SpeedDialAction,
    place: SpeedDialPlaces.Place,
    motion: DialMotion,
    hasWord: Boolean,
    onClick: () -> Unit,
) {
    val main = if (action.isMain) rememberMainAction(action.label, onClick) else null
    Disc(action.look(), at(place).then(motion.to(place)), main, onClick)
    val word = place.word?.takeIf { hasWord } ?: return
    Box(
        Modifier
            .align(Alignment.Center)
            .offset((word.right - word.width / 2).dp, (word.bottom - TARGET.value / 2).dp)
            .size(word.width.dp, TARGET)
            .then(motion.to(place)),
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

private class DiscLook(val icon: Int, val label: Int, val tint: Color, val surface: Color)

@Composable
private fun SpeedDialAction.look() = DiscLook(icon, label, tint, palette.panel)

// Opaque over the map, in the middle of what a finger needs.
@Composable
private fun Disc(look: DiscLook, modifier: Modifier, main: MainAction?, onClick: () -> Unit) {
    val description = stringResource(look.label)
    Box(
        modifier =
            modifier
                .size(TARGET)
                .then(main?.modifier ?: Modifier)
                .semantics { contentDescription = description }
                .clickable(interactionSource = null, indication = null, role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Box(
            Modifier
                .size(DISC)
                .background(look.surface, CircleShape)
                .border(1.dp, palette.primaryText.copy(alpha = EDGE_ALPHA), CircleShape),
            contentAlignment = Alignment.Center,
        ) {
            val face =
                @Composable {
                    Icon(
                        painterResource(look.icon),
                        contentDescription = null,
                        tint = look.tint,
                        modifier = Modifier.size(ICON),
                    )
                }
            if (main == null) face() else main.Hint(face)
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

/**
 * Where the buttons of a [SpeedDial] are, in dp from the middle of a round screen [diameter] wide: the main one at the
 * bottom, the actions from it up along the right rim, the first at the top. What would come to the clock goes to the
 * other side of the main button (the fourth on 192 dp). Each is [TARGET] wide, whole inside the circle.
 */
internal class SpeedDialPlaces(diameter: Float, count: Int) {
    class Place(val x: Float, val y: Float, val word: Word? = null)

    /** The room for an action's word, from the rim to its button; it grows up from [bottom]. */
    class Word(val right: Float, val bottom: Float, val width: Float, val lines: Int)

    private val radius = diameter / 2
    private val center = radius - TARGET.value / 2

    // The next target touches the one before it.
    private val step = 2 * asin(TARGET.value / 2 / center)

    val main = Place(0f, center)
    val actions: List<Place>

    init {
        val beside = min(count, (MAX_ANGLE / step).toInt())
        val others = List(count - beside) { Place(-center * sin(step * (it + 1)), center * cos(step * (it + 1))) }
        // From the main button up: each word beside its button, but over the one before and what is at the left.
        var highest = (others + main).minOf { it.y } - DISC.value / 2 - 1
        val upward =
            List(beside) { i ->
                val x = center * sin(step * (i + 1))
                val y = center * cos(step * (i + 1))
                val word = word(x - TARGET.value / 2, min(y + LINE / 2, highest), lines = if (i == 0) 1 else 2)
                highest = word.bottom - LINE - 1
                Place(x, y, word)
            }
        actions = upward.reversed() + others
    }

    private fun word(right: Float, bottom: Float, lines: Int): Word {
        val edge = max(abs(bottom), abs(bottom - LINE * lines))
        return Word(right, bottom, right + sqrt(radius * radius - edge * edge) - WORD_GAP, lines)
    }
}

/** What of the bottom of the round map the dial's main button takes, in the dp of the screens' own scale. */
@Composable
internal fun speedDialHeight(): Dp = TARGET * (watchDensity().density / LocalDensity.current.density)

// The dp of the watch, not of the screens drawn smaller on a small one (ScaledToWatch): a finger is not smaller there.
// The text is.
@Composable
internal fun watchDensity(): Density {
    val scaled = LocalDensity.current
    val density = LocalConfiguration.current.densityDpi / DisplayMetrics.DENSITY_DEFAULT.toFloat()
    return Density(density, scaled.fontScale * scaled.density / density)
}

// Not nearer to the top: the clock is there.
private const val MAX_ANGLE = (120 * PI / 180).toFloat()

// A word's line with its background.
private const val LINE = 23f
private const val WORD_GAP = 4f
private val WORD_CORNER = 12.dp
private val TARGET = 48.dp
private val DISC = 42.dp
private val ICON = 22.dp
private const val SCRIM_ALPHA = 0.3f
private const val EDGE_ALPHA = 0.3f
private const val OPEN_MS = 250
private const val FADE_MS = 150
private const val PREFS = "speed_dial"
private const val WORDED_OPENINGS = 3
