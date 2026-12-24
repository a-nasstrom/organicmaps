package app.organicmaps.wear.ui

import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnScope
import androidx.wear.compose.material3.LocalTextStyle
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.transformedHeight

/**
 * The rows of a list. Each row shrinks and narrows toward the round screen's top and bottom edges, as the system's
 * lists do (Material 3's surface transformations), so that a small screen shows whole rows rather than cut ones.
 */
internal class ListRows(
    private val column: TransformingLazyColumnScope,
    private val spec: TransformationSpec,
    private val target: ScrollTarget = ScrollTarget(),
) {
    private var endsPlain = false
    private var count = 0

    init {
        target.index = null
    }

    /** The next row is where the list scrolls when its ListScreen's scroll key changes. */
    fun scrollTarget() {
        target.index = count
    }

    fun row(content: @Composable (Modifier, SurfaceTransformation) -> Unit) {
        endsPlain = false
        count++
        column.item {
            content(Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec))
        }
    }

    /** Text without a surface: it keeps its size, as the watchOS app's list text. */
    fun plain(content: @Composable () -> Unit) {
        endsPlain = true
        count++
        column.item { content() }
    }

    /** What does not narrow toward the rim must scroll up from it to be seen whole: room under it. */
    fun end() {
        if (!endsPlain) return
        column.item {
            Spacer(Modifier.height((LocalConfiguration.current.screenHeightDp * END_SHARE).dp))
        }
    }

    private companion object {
        const val END_SHARE = 0.07f
    }
}

/**
 * A line that runs along when it does not fit, as Marquee in the watchOS app: still for a moment, then round to its
 * start again, as long as it is seen. Without this the line would stop after a few rounds, cut.
 */
internal fun Modifier.marquee() =
    basicMarquee(iterations = Int.MAX_VALUE, repeatDelayMillis = PAUSE_MS, initialDelayMillis = PAUSE_MS)

private const val PAUSE_MS = 2000

/** A label in one line running along it rather than cut or wrapped. */
@Composable
internal fun Marquee(
    text: String,
    modifier: Modifier = Modifier,
    style: TextStyle = LocalTextStyle.current,
    color: Color = Color.Unspecified,
) {
    Text(text, modifier = modifier.marquee(), style = style, color = color, maxLines = 1)
}

/**
 * As [Marquee], a line too long first in a smaller size, down to the last of [FIT_SCALES], then running: a title of a
 * tile or a row (S15), as on watchOS.
 */
@Composable
internal fun FittingMarquee(text: String, style: TextStyle = LocalTextStyle.current, color: Color = Color.Unspecified) {
    // The width it is given, read after layout: no SubcomposeLayout (BoxWithConstraints), which a button's label,
    // measured by its intrinsics, cannot hold.
    var available by remember { mutableIntStateOf(0) }
    val measurer = rememberTextMeasurer()
    // Measured in every size tried: neither the letter spacing nor the rounding scales, and a pixel over would run.
    val fitted = remember(text, style, available) {
        val sizes = FIT_SCALES.map { style.copy(fontSize = style.fontSize * it) }
        if (available == 0) return@remember style
        sizes.firstOrNull { measurer.measure(text, it, maxLines = 1).size.width <= available } ?: sizes.last()
    }
    Marquee(
        text,
        modifier = Modifier.fillMaxWidth().onSizeChanged { available = it.width },
        style = fitted,
        color = color,
    )
}

/**
 * A label of a row in the app's own words, read at once: in up to two lines of whole words, in a smaller size where
 * they need it, running only when none fits. Names of the user's things and of places run in one line ([Marquee]).
 */
@Composable
internal fun RowLabel(text: String, style: TextStyle = LocalTextStyle.current, maxLines: Int = 2) {
    var step by remember(text, style) { mutableIntStateOf(0) }
    val scale = FIT_SCALES.getOrNull(step) ?: return Marquee(text, style = style)
    Text(
        text,
        style = style.copy(fontSize = style.fontSize * scale),
        maxLines = maxLines,
        onTextLayout = {
            // A word wider than the line is broken, which is no overflow.
            val widestWord = it.multiParagraph.intrinsics.minIntrinsicWidth
            if (it.hasVisualOverflow || widestWord > it.layoutInput.constraints.maxWidth) step++
        },
    )
}

/** What a choice in a row means: a sentence. */
@Composable
internal fun RowHint(text: String) = RowLabel(text, maxLines = HINT_LINES)

/** The title of a list or a question, centered as the top of a round screen is narrow; a long name runs. */
@Composable
internal fun ListTitle(text: String, style: TextStyle = LocalTextStyle.current) =
    RowLabel(text, style.copy(textAlign = TextAlign.Center))

private const val HINT_LINES = 4
internal val FIT_SCALES = listOf(1f, 0.95f, 0.9f, 0.85f, 0.8f, 0.75f)

@Composable
internal fun Marquee(text: AnnotatedString) {
    Text(text, maxLines = 1, modifier = Modifier.marquee())
}

/** Where a list scrolls to, marked while its rows are listed. */
internal class ScrollTarget {
    var index: Int? = null
}
