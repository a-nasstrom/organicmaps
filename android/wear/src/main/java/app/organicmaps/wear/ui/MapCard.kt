package app.organicmaps.wear.ui

import androidx.compose.animation.Crossfade
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.em
import androidx.wear.compose.foundation.LocalReduceMotion
import androidx.wear.compose.material3.MaterialTheme
import app.organicmaps.wear.R

/**
 * What the one card at the bottom of the map tells, as MapCardContent in the watchOS app: without what is [below] the
 * title is in the middle of the height; [spoken] is said in the title's place, [climb] is shown after it, smaller.
 */
internal data class MapCardContent(
    val title: String,
    val spoken: String = title,
    val climb: String? = null,
    val below: String? = null,
    val main: Main? = null,
) {
    /** The one round button: blue goes on, green starts, a wait has the system's ring in its place. */
    sealed interface Main {
        data object Wait : Main

        data class GoOn(val icon: Int, val label: Int) : Main

        data class Start(val icon: Int) : Main
    }
}

/**
 * Two lines of words in the lens and one round main button at its right end by the rim; the cross is at the map's top
 * right. Beside a panel the words and the button are where a place's card and its dial are. From one content to the
 * next the card stays, they cross-fade.
 */
@Composable
internal fun BoxScope.MapCard(
    content: MapCardContent,
    places: MapCardPlaces,
    onOpen: (() -> Unit)?,
    onMain: () -> Unit,
) {
    val fade = if (LocalReduceMotion.current) snap<Float>() else tween(FADE_MS)
    // Told as it changes: that the building began, then the route built.
    val told = Modifier.semantics { liveRegion = LiveRegionMode.Polite }
    val start = rememberBottomPlaces(places.screen).start
    if (places.besidePanel != null) {
        BottomCard(CardTitle(content.title, content.spoken), onClose = null, places.besidePanel.then(told), onOpen) {
            content.below?.let { Subtitle(it, Modifier.marquee()) }
        }
    } else {
        Lens(places.screen, lines = 2, onOpen) {
            Crossfade(content, told, animationSpec = fade, label = "words") { LensWords(it) }
        }
    }
    val at =
        if (places.besidePanel != null) {
            Modifier.align(Alignment.BottomCenter)
        } else {
            Modifier.align(Alignment.Center).offset(start.x, start.y)
        }
    Crossfade(content.main, at, animationSpec = fade, label = "button") { main ->
        if (main != null) MainButton(main, onMain)
    }
}

/** A [screen] so wide; [besidePanel] is the card's place there, null without a panel. */
internal class MapCardPlaces(val screen: Dp, val besidePanel: Modifier? = null)

@Composable
private fun LensWords(content: MapCardContent) {
    val title = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.SemiBold, textAlign = TextAlign.Center)
    Column(
        Modifier.offset(y = if (content.below == null) LENS_LINE / 2 else 0.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        FittingMarquee(
            remember(content) { titleWithClimb(content) },
            title,
            spoken = if (content.climb == null) content.spoken else titleWithClimb(content).text,
        )
        content.below?.let { LensBelow(it) }
    }
}

// "4.2 km ↗ 202 m", the climb smaller.
private fun titleWithClimb(content: MapCardContent) = buildAnnotatedString {
    append(content.title)
    content.climb?.let {
        append("  ")
        withStyle(SpanStyle(fontSize = CLIMB_SHARE.em, fontWeight = FontWeight.Medium)) { append(it) }
    }
}

@Composable
private fun MainButton(main: MapCardContent.Main, onClick: () -> Unit) {
    when (main) {
        // The words tell it.
        MapCardContent.Main.Wait ->
            Box(Modifier.size(touchTarget()).keepTouches(), Alignment.Center) {
                val plate = palette.panel.copy(alpha = PANEL_ALPHA)
                Box(Modifier.size(RIM_BUTTON).overMap().background(plate, CircleShape), Alignment.Center) {
                    Waiting(Modifier.size(RING))
                }
            }

        is MapCardContent.Main.GoOn -> MainButton(main.icon, main.label, RoundLook.Fill.ACTION, onClick)

        is MapCardContent.Main.Start -> MainButton(main.icon, R.string.p2p_start, RoundLook.Fill.GOOD, onClick)
    }
}

@Composable
private fun MainButton(icon: Int, label: Int, fill: RoundLook.Fill, onClick: () -> Unit) {
    val main = rememberMainAction(label, onClick)
    RoundButton(icon, label, main.modifier, onClick, RoundLook(main, fill))
}

private const val FADE_MS = 200
private const val CLIMB_SHARE = 0.85f
private val RING = 26.dp
