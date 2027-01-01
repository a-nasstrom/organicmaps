package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.BackChoice

/**
 * The outing's controls as small cards, two in a row, first behind the map: the core's choice and order
 * (wearable::screen::GetCards), the same as on watchOS. One that does nothing now is pale and keeps its place, so that
 * nothing moves under the finger.
 */
@Composable
internal fun OutingCards(state: AppState, onStop: () -> Unit, onBack: (List<BackChoice>) -> Unit) {
    val workout = state.navigator.workout
    val setting = state.settings.backSetting
    // Read for the cards to follow them: the way back is offered by the position, Continue by the pause.
    workout.values
    workout.pause
    val cards = ScreenLists.cards(workout.outingSession, setting.ordinal, workout.events.countsLaps)
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 2.dp),
        verticalArrangement = Arrangement.spacedBy(CARD_GAP),
    ) {
        cards.chunked(2).forEach { row ->
            Row(Modifier.withinScreen(), Arrangement.spacedBy(CARD_GAP)) {
                row.forEach { (card, isEnabled) ->
                    Card(card.look(), isEnabled, Modifier.weight(1f)) {
                        when (card) {
                            ScreenLists.Card.PAUSE -> state.navigator.setPausedByUser(true)
                            ScreenLists.Card.CONTINUE -> state.navigator.setPausedByUser(false)
                            ScreenLists.Card.MARK -> state.onMarkPlace?.invoke()
                            ScreenLists.Card.BACK -> onBack(workout.backChoices(setting))
                            ScreenLists.Card.STOP -> onStop()
                            ScreenLists.Card.LAP -> workout.markLap()
                        }
                    }
                }
            }
        }
    }
}

private class CardLook(val icon: Int, val title: Int, val color: Color)

@Composable
private fun ScreenLists.Card.look(): CardLook = when (this) {
    ScreenLists.Card.PAUSE -> CardLook(R.drawable.ic_pause, R.string.watch_pause, palette.pause)
    ScreenLists.Card.CONTINUE -> CardLook(R.drawable.ic_play, R.string.continue_button, palette.good)
    ScreenLists.Card.MARK -> CardLook(R.drawable.ic_mark, R.string.watch_mark, palette.accent)
    ScreenLists.Card.BACK -> CardLook(R.drawable.ic_back_to_start, R.string.watch_back, palette.primaryText)
    ScreenLists.Card.STOP -> CardLook(R.drawable.ic_close, R.string.navigation_stop_button, palette.danger)
    ScreenLists.Card.LAP -> CardLook(R.drawable.ic_lap, R.string.watch_lap, palette.pause)
}

// A tile as a metric's, its symbol in place of the value.
@Composable
private fun Card(look: CardLook, isEnabled: Boolean, modifier: Modifier, onClick: () -> Unit) {
    Column(
        modifier =
            modifier
                .alpha(if (isEnabled) 1f else DISABLED_ALPHA)
                .clip(RoundedCornerShape(CARD_CORNER))
                .background(palette.cardSurface)
                .clickable(enabled = isEnabled, role = Role.Button, onClick = onClick)
                .height(CARD_HEIGHT)
                .padding(horizontal = 8.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(2.dp, Alignment.CenterVertically),
    ) {
        Icon(painterResource(look.icon), contentDescription = null, Modifier.size(CARD_ICON), tint = look.color)
        Marquee(
            stringResource(look.title),
            style = MaterialTheme.typography.labelMedium,
            color = palette.primaryText,
        )
    }
}

/** What a dialog asks or tells, in whole lines: a title has three by default, and a longer question was cut. */
@Composable
internal fun QuestionText(text: String, style: TextStyle = MaterialTheme.typography.bodyMedium) {
    Text(
        text,
        style = style.ofItsWords(),
        textAlign = TextAlign.Center,
        maxLines = Int.MAX_VALUE,
    )
}

/** Where to go back to, one question: a mark or the start, and when they differ also how. */
@Composable
internal fun BackDialog(choices: List<BackChoice>, onDismiss: () -> Unit, onBack: (BackChoice) -> Unit) {
    ScaledDialog(choices.ifEmpty { null }, onDismiss) { asked ->
        val tellsHow = asked.distinctBy { it.isByTrack }.size > 1
        ListScreen(stringResource(R.string.watch_back)) {
            asked.forEach { choice ->
                val target = if (choice.mark == 0) R.string.watch_back_to_the_start else R.string.watch_back_to_mark
                val how = if (choice.isByTrack) R.string.watch_back_same_way else R.string.watch_back_by_route
                row { modifier, transformation ->
                    FilledTonalButton(
                        onClick = { onBack(choice) },
                        modifier = modifier,
                        transformation = transformation,
                        label = { Marquee(stringResource(target)) },
                        secondaryLabel = if (tellsHow) ({ Marquee(stringResource(how)) }) else null,
                    )
                }
            }
        }
    }
}

private val CARD_GAP = 4.dp
private val CARD_CORNER = 16.dp
private val CARD_HEIGHT = 60.dp
private val CARD_ICON = 26.dp
private const val DISABLED_ALPHA = 0.4f
