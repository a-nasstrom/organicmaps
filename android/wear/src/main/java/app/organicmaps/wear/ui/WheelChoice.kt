package app.organicmaps.wear.ui

import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.nestedscroll.NestedScrollConnection
import androidx.compose.ui.input.nestedscroll.NestedScrollSource
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.Velocity
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.em
import androidx.wear.compose.foundation.rotary.rotaryScrollable
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Picker
import androidx.wear.compose.material3.PickerDefaults
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.rememberPickerState
import kotlinx.coroutines.flow.drop
import kotlinx.coroutines.flow.filter

/**
 * What a wheel chooses from; [description] tells an option to a screen reader. [onTurn] is told each option passed, to
 * keep it; [onRest] the end of the turning, to show it: a list composed anew in the middle of a swipe takes the swipe
 * over from the wheel.
 */
internal class WheelChoice<T>(
    val options: List<T>,
    val selected: T,
    val description: (T) -> String,
    val onTurn: (T) -> Unit,
    val onRest: () -> Unit = {},
)

/**
 * A number by a wheel, the platform's picker, turned by a swipe or the crown while it [isActive]; otherwise it leaves
 * both to the list it is in, so that the list is scrolled past it.
 */
@Composable
internal fun <T> Wheel(
    choice: WheelChoice<T>,
    isActive: Boolean,
    modifier: Modifier = Modifier,
    option: @Composable (T) -> Unit,
) {
    val latest by rememberUpdatedState(choice)
    val options = choice.options
    // Other options, as of the other way of travel, are another wheel.
    key(options) {
        val state =
            rememberPickerState(
                initialNumberOfOptions = options.size,
                initiallySelectedIndex = options.indexOf(choice.selected).coerceAtLeast(0),
                shouldRepeatOptions = false,
            )
        // The crown turns what has the focus.
        val focus = remember { FocusRequester() }
        LaunchedEffect(isActive) { if (isActive) focus.requestFocus() }
        LaunchedEffect(state) {
            snapshotFlow { state.selectedOptionIndex }.drop(1).collect { latest.onTurn(options[it]) }
        }
        LaunchedEffect(state) {
            snapshotFlow { state.isScrollInProgress }.drop(1).filter { !it }.collect { latest.onRest() }
        }
        val behavior = PickerDefaults.rotarySnapBehavior(state)
        Picker(
            state = state,
            contentDescription = { choice.description(options[state.selectedOptionIndex]) },
            modifier = modifier.nestedScroll(KeepLeftover).rotaryScrollable(behavior, focus),
            userScrollEnabled = isActive,
            rotaryScrollableBehavior = null,
        ) { index -> option(options[index]) }
    }
}

/** A wheel in a list under its title: a tap makes it the active one, framed, as watchOS's. */
@Composable
internal fun <T> WheelRow(
    title: String,
    choice: WheelChoice<T>,
    isActive: Boolean,
    onActivate: () -> Unit,
    option: @Composable (T) -> Unit,
) {
    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = ROW_MARGIN),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        Marquee(
            title,
            style = MaterialTheme.typography.bodyExtraSmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        // Named by its title: the wheel inside tells its value.
        val activating =
            if (isActive) {
                Modifier
            } else {
                Modifier.clickable(onClick = onActivate).semantics { contentDescription = title }
            }
        val frame = if (isActive) palette.accent else palette.secondaryText.copy(alpha = IDLE_FRAME_ALPHA)
        Box(
            modifier =
                Modifier
                    .fillMaxWidth(FRAME_SHARE)
                    .height(ROW_HEIGHT)
                    .clip(FRAME)
                    .border(if (isActive) 2.dp else 1.dp, frame, FRAME)
                    .then(activating),
            contentAlignment = Alignment.Center,
        ) {
            Wheel(choice, isActive, Modifier.fillMaxSize()) {
                Box(Modifier.height(OPTION_HEIGHT), contentAlignment = Alignment.Center) { option(it) }
            }
        }
    }
}

/** A number of a wheel, heavy and round as the side panel's; a word among them, as "Automatic", as large as it fits. */
@Composable
internal fun WheelNumber(text: String, isLarge: Boolean = false) {
    val typography = MaterialTheme.typography
    val full =
        (if (isLarge) typography.numeralMedium else typography.numeralExtraSmall).copy(
            color = palette.primaryText,
            fontWeight = FontWeight.ExtraBold,
            letterSpacing = OUTLINE.em,
        )
    val measurer = rememberTextMeasurer()
    BoxWithConstraints(Modifier.padding(horizontal = NUMBER_MARGIN)) {
        val style =
            remember(text, full, constraints.maxWidth) {
                val needed = measurer.measure(text, full, maxLines = 1, softWrap = false).size.width
                full.copy(fontSize = full.fontSize * (constraints.maxWidth.toFloat() / needed).coerceAtMost(1f))
            }
        val width = with(LocalDensity.current) { style.fontSize.toPx() * OUTLINE }
        val outline = Stroke(width, join = StrokeJoin.Round, cap = StrokeCap.Round)
        Text(text, style = style, maxLines = 1)
        Text(text, style = style.copy(drawStyle = outline), maxLines = 1, modifier = Modifier.clearAndSetSemantics {})
    }
}

// Past its first or last option the wheel does not go on with the list around it.
private object KeepLeftover : NestedScrollConnection {
    override fun onPostScroll(consumed: Offset, available: Offset, source: NestedScrollSource): Offset = available

    override suspend fun onPostFling(consumed: Velocity, available: Velocity): Velocity = available
}

private val ROW_MARGIN = 10.dp
private val NUMBER_MARGIN = 10.dp

// Beside it the list is scrolled.
private const val FRAME_SHARE = 0.75f
private val ROW_HEIGHT: Dp = 50.dp
private val OPTION_HEIGHT = 28.dp
private val FRAME = RoundedCornerShape(18.dp)
private const val IDLE_FRAME_ALPHA = 0.5f
private const val OUTLINE = 0.03f
