package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.absolutePadding
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.paneTitle
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R

/**
 * The card of a stop passed by, in the place of [MapCard]: the stop's mark as on the map, its letter the [content]'s
 * title, and how far it is, on a plate over one wide button along the rim: the system's, or beside a panel one of
 * its kind. It rises from the bottom, as the lens does.
 */
@Composable
internal fun BoxScope.SkipStopCard(
    content: MapCardContent,
    places: MapCardPlaces,
    growth: CardGrowth,
    onSkip: () -> Unit,
) {
    val panelWidth = places.panelWidth
    val label = stringResource(R.string.watch_skip_stop, content.title.text)
    // Said once, as the card comes: the distance changes with each position.
    val told = remember(content.id) { label + ", " + content.below?.spoken }
    val rise = Modifier.graphicsLayer { translationY = (1 - growth.share()) * RISE.toPx() }
    Column(
        Modifier.align(Alignment.BottomCenter).fillMaxWidth().then(places.onCard).semantics { paneTitle = told },
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        if (panelWidth > 0.dp) {
            val height = touchTarget() + GAP
            // Both over the middle of the word's line, which the rim cuts at the right.
            val line = Modifier.absolutePadding(left = panelWidth, right = rimAt(places.screen, height - WORD_BOTTOM))
            StopPlate(content, line.then(rise).padding(bottom = GAP))
            BesidePanelButton(label, panelWidth, height, line, onSkip)
        } else {
            StopPlate(content, rise.then(growth.fading(from = 0.4f, to = 1f)))
            // On the small watches the system's smallest button is lower than a finger: pressed in the gap over it too.
            val presses = remember { MutableInteractionSource() }
            Box(
                Modifier
                    .width(places.screen / 2)
                    .height(maxOf(touchTarget() - EDGE_HEIGHT, GAP))
                    .clickable(presses, indication = null, onClick = onSkip)
                    .clearAndSetSemantics {},
            )
            val main = rememberMainAction(R.string.watch_skip, onSkip)
            EdgeButton(
                onSkip,
                main.modifier.overMap().then(rise).semantics { contentDescription = label },
                EdgeButtonSize.ExtraSmall,
                colors = ButtonDefaults.buttonColors(containerColor = palette.action, contentColor = Color.White),
                interactionSource = presses,
            ) { Box(Modifier.widerThanGiven()) { Word() } }
        }
    }
}

@Composable
private fun StopPlate(content: MapCardContent, modifier: Modifier) {
    val spoken = listOfNotNull(content.title.spoken, content.below?.spoken).joinToString()
    LanguageDirection {
        Row(
            modifier
                .overMap()
                .clip(CircleShape)
                .background(palette.panel)
                .keepTouches()
                .said(spoken)
                .height(26.dp)
                .padding(start = 4.dp, end = 10.dp),
            Arrangement.spacedBy(5.dp),
            Alignment.CenterVertically,
        ) {
            Box(Modifier.size(18.dp).background(palette.stop, CircleShape), Alignment.Center) {
                Text(
                    content.title.text,
                    color = palette.stopLetter,
                    style = MaterialTheme.typography.labelSmall,
                    fontWeight = FontWeight.Bold,
                    maxLines = 1,
                )
            }
            Text(
                content.below?.text.orEmpty(),
                color = palette.primaryText,
                style = MaterialTheme.typography.bodySmall,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
            )
        }
    }
}

@Composable
private fun BesidePanelButton(label: String, panelWidth: Dp, height: Dp, line: Modifier, onSkip: () -> Unit) {
    val main = rememberMainAction(R.string.watch_skip, onSkip)
    val shape =
        if (LocalConfiguration.current.isScreenRound) {
            RimShape(panelWidth, GAP, CORNER)
        } else {
            RoundedCornerShape(CORNER)
        }
    Box(
        main.modifier
            .fillMaxWidth()
            .height(height)
            .overMap()
            .clip(shape)
            .background(palette.action)
            .clickable(role = Role.Button, onClick = onSkip)
            .semantics { contentDescription = label },
    ) {
        Box(line.padding(horizontal = WORD_SIDE).fillMaxWidth().height(height - WORD_BOTTOM), Alignment.BottomCenter) {
            Word()
        }
    }
}

@Composable
private fun Word() = Marquee(
    stringResource(R.string.watch_skip),
    style = MaterialTheme.typography.bodySmall.copy(fontWeight = FontWeight.SemiBold),
    color = Color.White,
)

// So far from the top of the button at the bottom of the screen.
@Composable
private fun rimAt(screen: Dp, height: Dp): Dp =
    if (LocalConfiguration.current.isScreenRound) rimInset((screen - height).value, screen.value).dp else 0.dp

private val GAP = 3.dp

// Of the system's smallest button with what it keeps from the rim.
private val EDGE_HEIGHT = 50.dp
private val CORNER = 14.dp
private val WORD_SIDE = 7.dp

// Higher than the middle, where the rim leaves it wider.
private val WORD_BOTTOM = 25.dp
private val RISE = 80.dp
