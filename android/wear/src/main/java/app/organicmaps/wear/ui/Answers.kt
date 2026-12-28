package app.organicmaps.wear.ui

import androidx.compose.foundation.gestures.Orientation
import androidx.compose.foundation.gestures.ScrollableState
import androidx.compose.foundation.gestures.scrollable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.layout
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.AlertDialogContent
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.ButtonColors
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.Dialog
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.LocalTextStyle
import androidx.wear.compose.material3.MaterialTheme

/**
 * The one main answer of a screen, along the arc at its bottom: seen at once over the list, which ends above it (the
 * system's own comes only at the list's end). Its word is short and never runs: smaller or in two lines where a
 * language has it longer. [main]: pressed without a touch too.
 */
@Composable
internal fun MainAnswer(
    label: Int,
    onClick: () -> Unit,
    colors: ButtonColors = ButtonDefaults.buttonColors(),
    main: MainAction? = null,
    state: AnswerState = AnswerState.READY,
) {
    EdgeButton(onClick, main?.modifier ?: Modifier, EdgeButtonSize.Small, state != AnswerState.DISABLED, colors) {
        val word: @Composable () -> Unit = {
            WrappingText(stringResource(label), LocalTextStyle.current.copy(textAlign = TextAlign.Center))
        }
        val isWaiting = state == AnswerState.WAITING
        if (isWaiting) Waiting(Modifier.size(SPINNER))
        Box(if (isWaiting) Modifier.padding(start = 4.dp) else Modifier.widerThanGiven()) { main?.Hint(word) ?: word() }
    }
}

/** Waiting: with the spinner, pressed all the same. */
internal enum class AnswerState { READY, DISABLED, WAITING }

// The system leaves a wide margin beside the word, which a longer one needs.
internal fun Modifier.widerThanGiven() = layout { measurable, given ->
    val word = measurable.measure(given.copy(minWidth = 0, maxWidth = given.maxWidth + WORD_EXTRA.roundToPx()))
    val width = word.width.coerceIn(given.minWidth, given.maxWidth)
    layout(width, word.height) { word.place((width - word.width) / 2, 0) }
}

/** Where the [answer] is over a [list]: its rows go out of sight before it, a finger scrolls them from here too. */
@Composable
internal fun BoxScope.AnswerPlace(list: ScrollableState, answer: @Composable () -> Unit) {
    val back = MaterialTheme.colorScheme.background
    Box(
        Modifier
            .align(Alignment.BottomCenter)
            .fillMaxWidth()
            .drawBehind {
                val fade = Brush.verticalGradient(0f to Color.Transparent, 1f to back, endY = ANSWER_FADE.toPx())
                drawRect(fade)
            }.scrollable(list, Orientation.Vertical, reverseDirection = true)
            .padding(top = ANSWER_FADE)
            .height(ANSWER_HEIGHT),
        contentAlignment = Alignment.BottomCenter,
    ) { answer() }
}

/**
 * A question over any screen with its main [answer] on the arc and the others in the rows above it. A dialog is a
 * window of its own, in the watch's own scale: drawn in the screens' here, as all questions of the app.
 */
@Composable
internal fun AnswerDialog(
    visible: Boolean,
    question: @Composable () -> Unit,
    onDismiss: () -> Unit,
    answer: @Composable () -> Unit,
    rows: ListRows.() -> Unit = {},
) {
    ScaledDialog(visible, onDismiss) {
        ListLayout(answer = answer, form = ListForm.QUESTION) {
            plain(question)
            rows()
        }
    }
}

/** Another answer, in a row above the main one. */
internal fun ListRows.answerRow(label: Int, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(label)) },
        )
    }
}

/** A question answered by yes or no, by the system's two buttons; [name] is what it is about. */
@Composable
internal fun ConfirmDialog(
    visible: Boolean,
    question: String,
    onDismiss: () -> Unit,
    name: String? = null,
    onConfirm: () -> Unit,
) {
    ScaledDialog(visible, onDismiss) {
        AlertDialogContent(
            confirmButton = { AlertDialogDefaults.ConfirmButton(onClick = onConfirm) },
            // The name whole too, not running: what goes for good is read at once.
            title = {
                if (name == null) QuestionText(question) else QuestionText(name, MaterialTheme.typography.titleSmall)
            },
            dismissButton = { AlertDialogDefaults.DismissButton(onClick = onDismiss) },
            text = name?.let { { QuestionText(question) } },
        )
    }
}

@Composable
internal fun ScaledDialog(visible: Boolean, onDismiss: () -> Unit, content: @Composable () -> Unit) {
    Dialog(visible, onDismiss) { ScaledToWatch(content) }
}

private val SPINNER = 20.dp
private val WORD_EXTRA = 24.dp
private val ANSWER_FADE = 10.dp

// Of the system's small one with the room it keeps around itself.
private val ANSWER_HEIGHT = 62.dp

/** The room under a list's last row where the main answer is. */
internal val ANSWER_ROOM = ANSWER_HEIGHT + ANSWER_FADE
