package app.organicmaps.wear.ui

import androidx.compose.foundation.gestures.Orientation
import androidx.compose.foundation.gestures.ScrollableState
import androidx.compose.foundation.gestures.scrollable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.layout
import androidx.compose.ui.node.Ref
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.clearAndSetSemantics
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
 * language has it longer.
 */
@Composable
internal fun MainAnswer(label: Int, onClick: () -> Unit, colors: ButtonColors = ButtonDefaults.buttonColors()) {
    EdgeButton(onClick, buttonSize = EdgeButtonSize.Small, colors = colors) {
        Box(Modifier.widerThanGiven()) {
            WrappingText(stringResource(label), LocalTextStyle.current.copy(textAlign = TextAlign.Center))
        }
    }
}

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
 * window of its own, in the watch's own scale: drawn in the screens' here, as all questions of the app. All its words
 * are of what is [asked] about, see [ScaledDialog].
 */
@Composable
internal fun <T : Any> AnswerDialog(
    asked: T?,
    question: @Composable (T) -> Unit,
    onDismiss: () -> Unit,
    answer: @Composable (T) -> Unit,
    rows: ListRows.(T) -> Unit = {},
) {
    ScaledDialog(asked, onDismiss) { about ->
        ListLayout(answer = { answer(about) }, form = ListForm.QUESTION) {
            plain { question(about) }
            rows(about)
        }
    }
}

/** Another answer, in a row above the main one; [arguments] of its words. */
internal fun ListRows.answerRow(label: Int, vararg arguments: String, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(label, *arguments)) },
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
    ScaledDialog((question to name).takeIf { visible }, onDismiss) { (question, name) ->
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

/**
 * Open while something is [asked] about. The system fades it out after its answer, when that is null already: what was
 * asked about stays on it till it is gone, but is not to be answered again.
 */
@Composable
internal fun <T : Any> ScaledDialog(asked: T?, onDismiss: () -> Unit, content: @Composable (T) -> Unit) {
    val about = lastAsked(asked)
    if (asked != null) CoversMap()
    Dialog(asked != null, onDismiss) {
        ScaledToWatch {
            Box(Modifier.answered(asked == null), propagateMinConstraints = true) { about?.let { content(it) } }
        }
    }
}

@Composable
internal fun <T : Any> lastAsked(asked: T?): T? {
    val last = remember { Ref<T>() }
    if (asked != null) last.value = asked
    return last.value
}

// Neither a finger nor TalkBack reaches what is in it any more.
private fun Modifier.answered(isAnswered: Boolean) = if (!isAnswered) {
    this
} else {
    clearAndSetSemantics {}.pointerInput(Unit) {
        awaitPointerEventScope {
            while (true) awaitPointerEvent(PointerEventPass.Initial).changes.forEach { it.consume() }
        }
    }
}

private val WORD_EXTRA = 24.dp
private val ANSWER_FADE = 10.dp

// Of the system's small one with the room it keeps around itself.
private val ANSWER_HEIGHT = 62.dp

/** The room under a list's last row where the main answer is. */
internal val ANSWER_ROOM = ANSWER_HEIGHT + ANSWER_FADE
