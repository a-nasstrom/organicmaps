package app.organicmaps.wear.ui

import androidx.compose.animation.Crossfade
import androidx.compose.animation.ExperimentalAnimationApi
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.animation.core.updateTransition
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.LocalReduceMotion
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.MaterialTheme
import app.organicmaps.wear.R

/**
 * What the one card at the bottom of the map tells, as MapCardContent in the watchOS app: without what is [below] the
 * title is in the middle of the height; what is spoken is said in a line's place; a title that [isNumber], what a route
 * is chosen by, is large. [id] is of what it tells: the words of another cross-fade, those of the same change in place.
 */
internal data class MapCardContent(
    val id: Any,
    val title: Line,
    val isNumber: Boolean = false,
    val below: Line? = null,
    val main: Main? = null,
    /** Not until it is known what the button acts on; the button is there. */
    val isKnown: Boolean = true,
    val isMainEnabled: Boolean = true,
) {
    data class Line(val text: String, val spoken: String = text, val isError: Boolean = false)

    /**
     * The one round button: blue goes on, green starts, red removes, a wait has the system's ring in its place, a
     * download its progress from 0 to 1.
     */
    sealed interface Main {
        data object Wait : Main

        data class Progress(val share: Float) : Main

        data class GoOn(val icon: Int, val label: Int) : Main

        data class Start(val icon: Int, val label: Int = R.string.p2p_start) : Main

        /** Never by the gesture of the main action. */
        data class Remove(val label: Int) : Main

        /** The same while only the progress changes. */
        val face: Any get() = if (this is Progress) Progress::class else this
    }
}

/** What a tap on the words does, if anything, and what the round button does. */
internal class MapCardActions(val open: (() -> Unit)?, val main: () -> Unit, val openLabel: Int = R.string.details)

/** How much of the card has come: the button is there first, then the lens rises. */
internal class CardGrowth(val share: () -> Float) {
    /** What comes or goes in this part of the card's way. */
    fun fading(from: Float, to: Float) = Modifier.graphicsLayer {
        alpha = ((share() - from) / (to - from)).coerceIn(0f, 1f)
    }
}

/**
 * Two lines of words in the lens and one round main button at its right end by the rim; the cross is at the map's top
 * right. Beside a panel the words and the button are where a place's card and its dial are. From one content to the
 * next the card stays, they cross-fade.
 */
@OptIn(ExperimentalAnimationApi::class)
@Composable
internal fun BoxScope.MapCard(
    content: MapCardContent,
    places: MapCardPlaces,
    growth: CardGrowth,
    actions: MapCardActions,
) {
    val fade = if (LocalReduceMotion.current) snap<Float>() else tween(FADE_MS)
    // Told as it changes: that the building began, then the route built.
    val told = Modifier.semantics { liveRegion = LiveRegionMode.Polite }
    val start = rememberBottomPlaces(places.screen).start
    val open = actions.open.takeIf { content.isKnown }
    if (places.besidePanel != null) {
        val card = places.besidePanel.then(places.onCard).then(told)
        BottomCard(content.title.text, card, open, spoken = content.title.spoken) {
            content.below?.let { below ->
                val color = if (below.isError) palette.danger else MaterialTheme.colorScheme.onSurfaceVariant
                Box(Modifier.spokenAs(below)) {
                    ClimbMarquee(below.text, MaterialTheme.typography.bodyExtraSmall, color)
                }
            }
        }
    } else {
        Lens(LensPlace(places.screen, lines = 2, growth.share), open, actions.openLabel, places.onCard) {
            val words = told.then(growth.fading(WORDS_FROM, to = 1f))
            updateTransition(content, label = "words").Crossfade(words, fade, { it.id }) { LensWords(it) }
        }
    }
    val at =
        if (places.besidePanel != null) {
            Modifier.align(Alignment.BottomCenter)
        } else {
            Modifier.align(Alignment.Center).offset(start.x, start.y)
        }
    updateTransition(content, label = "button")
        .Crossfade(at.then(growth.fading(0f, BUTTON_TO)), fade, { it.main?.face }) { shown ->
            shown.main?.let { MainButton(it, shown.isKnown && shown.isMainEnabled, actions.main) }
        }
}

@Composable
private fun Modifier.spokenAs(line: MapCardContent.Line) = if (line.spoken == line.text) this else said(line.spoken)

/**
 * A [screen] so wide, [panelWidth] of it a panel's at the left; [besidePanel] is the card's place there, null without
 * one; [onCard] is on either form.
 */
internal class MapCardPlaces(
    val screen: Dp,
    val panelWidth: Dp = 0.dp,
    val besidePanel: Modifier? = null,
    val onCard: Modifier = Modifier,
)

@Composable
private fun LensWords(content: MapCardContent) {
    val typography = MaterialTheme.typography
    val title =
        if (content.isNumber) {
            typography.titleLarge.inLens().copy(fontWeight = FontWeight.Bold)
        } else {
            typography.titleSmall.inLens().copy(fontWeight = FontWeight.SemiBold)
        }
    Column(
        Modifier.offset(y = if (content.below == null) LENS_LINE / 2 else 0.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        // Of one size however long, as a place's name: too long, it runs.
        Box(Modifier.lineHeight(title).spokenAs(content.title)) {
            Marquee(content.title.text, Modifier.fillMaxWidth(), title)
        }
        content.below?.let { below ->
            Box(Modifier.spokenAs(below)) { LensBelow(below.text, palette.danger.takeIf { below.isError }) }
        }
    }
}

@Composable
private fun MainButton(main: MapCardContent.Main, isEnabled: Boolean, onClick: () -> Unit) {
    when (main) {
        // The words tell them.
        MapCardContent.Main.Wait -> Ring { Waiting(it) }

        is MapCardContent.Main.Progress -> Ring { size ->
            CircularProgressIndicator(progress = { main.share }, size.clearAndSetSemantics {}, strokeWidth = RING_WIDTH)
        }

        is MapCardContent.Main.GoOn -> MainButton(main.icon, main.label, RoundLook.Fill.ACTION, isEnabled, onClick)

        is MapCardContent.Main.Start -> MainButton(main.icon, main.label, RoundLook.Fill.GOOD, isEnabled, onClick)

        is MapCardContent.Main.Remove ->
            RoundButton(R.drawable.ic_delete, main.label, Modifier, onClick, RoundLook(fill = RoundLook.Fill.DANGER))
    }
}

// In the button's place.
@Composable
private fun Ring(ring: @Composable (Modifier) -> Unit) {
    Box(Modifier.size(touchTarget()).keepTouches(), Alignment.Center) {
        // Opaque: the map's names were read through the thin ring.
        Box(Modifier.size(RIM_BUTTON).overMap().background(palette.panel, CircleShape), Alignment.Center) {
            ring(Modifier.size(RING))
        }
    }
}

@Composable
private fun MainButton(icon: Int, label: Int, fill: RoundLook.Fill, isEnabled: Boolean, onClick: () -> Unit) {
    val main = if (isEnabled) rememberMainAction(label, onClick) else null
    RoundButton(icon, label, main?.modifier ?: Modifier, onClick, RoundLook(main, fill, isEnabled))
}

private const val FADE_MS = 200
private const val WORDS_FROM = 0.5f
private const val BUTTON_TO = 0.2f
private val RING = 26.dp
private val RING_WIDTH = 3.dp
