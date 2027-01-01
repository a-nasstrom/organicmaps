package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.InlineTextContent
import androidx.compose.foundation.text.appendInlineContent
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.Placeholder
import androidx.compose.ui.text.PlaceholderVerticalAlign
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.em
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnScope
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LocalTextStyle
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.transformedHeight
import app.organicmaps.wear.R

/**
 * The rows of a list. Each row shrinks and narrows toward the round screen's top and bottom edges, as the system's
 * lists do (Material 3's surface transformations), and as far as the circle asks for (RoundLists.kt), so that a small
 * screen shows whole rows rather than cut ones.
 */
internal class ListRows(
    private val column: TransformingLazyColumnScope,
    private val spec: TransformationSpec,
    private val target: ScrollTarget = ScrollTarget(),
    private val isScrolling: () -> Boolean = { false },
) {
    private var count = 0

    init {
        target.index = null
    }

    /** The next row is where the list scrolls when its ListScreen's scroll key changes. */
    fun scrollTarget() {
        target.index = count
    }

    fun row(content: @Composable (Modifier, SurfaceTransformation) -> Unit) {
        count++
        column.item {
            content(Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec))
        }
    }

    /** A row with its [bin] behind it, if it has one. */
    fun row(bin: RowBin?, content: @Composable (Modifier, SurfaceTransformation) -> Unit) {
        if (bin == null) return row(content)
        count++
        column.item { RowWithBin(bin, spec, isScrolling, content) }
    }

    /** Text or buttons without a surface of the row's: smaller only as far as a round screen would cut them. */
    fun plain(content: @Composable () -> Unit) = lines { Box(Modifier.withinScreen()) { content() } }

    /** More than one line of them (tiles, a table, a chart), each with its own Modifier.withinScreen. */
    fun lines(content: @Composable () -> Unit) {
        count++
        column.item { LinesItem(content) }
    }

    /** Room under the last row: two lines in it, or what does not narrow toward the rim, are cut there. */
    fun end() {
        column.item {
            Spacer(Modifier.height((LocalConfiguration.current.screenHeightDp * END_SHARE).dp.ofWatch()))
        }
    }

    private companion object {
        const val END_SHARE = 0.07f
    }
}

/** Between the rows: those drawn lower on a small watch are still a finger's 48 dp from one another. */
@Composable
internal fun rowSpacing(): Dp = (touchTarget() - ButtonDefaults.Height).coerceAtLeast(4.dp)

/**
 * A line that runs along when it does not fit, as Marquee in the watchOS app: still for a moment, then once round to
 * its start again ([runRound]), anew with another [text] than one counting on. Its text ends in an ellipsis where it
 * stands still ([LocalMovesOn]). The text is [ofItsWords].
 */
@Composable
internal fun Modifier.marquee(text: String): Modifier {
    if (!LocalMovesOn.current) return this
    val isRtl = isRtl(text)
    return marqueeFade(isRtl) { runRound(wordsOf(text), isRtl) }
}

/** A label, a value or a title in one line running along it rather than cut or wrapped. */
@Composable
internal fun Marquee(
    text: String,
    modifier: Modifier = Modifier,
    style: TextStyle = LocalTextStyle.current,
    color: Color = Color.Unspecified,
) {
    Text(
        text,
        modifier = modifier.marquee(text).saidInWords(text),
        style = style.ofItsWords(),
        color = color,
        textAlign = lineAlign(style),
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

/**
 * As [Marquee], a line too long first in a smaller size, down to the last of [FIT_SCALES], then running: a title of a
 * tile (S15), as on watchOS.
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

/** As [Marquee], across its width; its "↗" is our sign of the climb, the font's is too small. */
@Composable
internal fun ClimbMarquee(text: String, style: TextStyle, color: Color) {
    val line = remember(text) { withClimbSign(text) }
    val sign =
        InlineTextContent(Placeholder(1.em, 1.em, PlaceholderVerticalAlign.TextCenter)) {
            Icon(painterResource(R.drawable.ic_climb), contentDescription = null, Modifier.fillMaxSize(), tint = color)
        }
    Text(
        line,
        modifier = Modifier.fillMaxWidth().marquee(text).saidInWords(text),
        style = style.ofItsWords(),
        color = color,
        textAlign = lineAlign(style),
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
        inlineContent = mapOf(CLIMB to sign),
    )
}

private fun withClimbSign(text: String): AnnotatedString {
    val at = text.indexOf(CLIMB)
    if (at < 0) return AnnotatedString(text)
    return buildAnnotatedString {
        append(text.substring(0, at))
        appendInlineContent(CLIMB, CLIMB)
        append(text.substring(at + CLIMB.length))
    }
}

private const val CLIMB = "↗"

/** What a choice in a row means: a sentence. */
@Composable
internal fun RowHint(text: String) = WrappingText(text, maxLines = HINT_LINES)

/**
 * What is read whole, a sentence or a place's hours and coordinates: in lines of whole words, in a smaller size where
 * they need it, running only when none fits. Labels, values and titles run in one line ([Marquee]).
 */
@Composable
internal fun WrappingText(text: String, style: TextStyle = LocalTextStyle.current, maxLines: Int = 2) {
    var step by remember(text, style) { mutableIntStateOf(0) }
    val scale = FIT_SCALES.getOrNull(step) ?: return Marquee(text, style = style)
    Text(
        text,
        style = style.copy(fontSize = style.fontSize * scale).ofItsWords(),
        textAlign = lineAlign(style),
        maxLines = maxLines,
        onTextLayout = {
            // A word wider than the line is broken, which is no overflow.
            val widestWord = it.multiParagraph.intrinsics.minIntrinsicWidth
            if (it.hasVisualOverflow || widestWord > it.layoutInput.constraints.maxWidth) step++
        },
    )
}

private const val HINT_LINES = 4
internal val FIT_SCALES = listOf(1f, 0.95f, 0.9f, 0.85f, 0.8f, 0.75f)

@Composable
internal fun Marquee(text: AnnotatedString) {
    Text(
        text,
        modifier = Modifier.marquee(text.text),
        style = LocalTextStyle.current.ofItsWords(),
        textAlign = lineAlign(LocalTextStyle.current),
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

/** The icon of a row: as wide in all rows of a list, so that their captions begin on one line. */
@Composable
internal fun IconSlot(width: Dp = ROW_ICON, content: @Composable BoxScope.() -> Unit) {
    Box(Modifier.width(width), contentAlignment = Alignment.Center, content = content)
}

private val ROW_ICON = 24.dp

/** The red bin with its words, as every removal; [iconWidth] as the other rows' of the list. */
internal fun ListRows.deleteRow(label: Int = R.string.delete, iconWidth: Dp = ROW_ICON, onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { IconSlot(iconWidth) { Icon(painterResource(R.drawable.ic_delete), contentDescription = null) } },
            label = { Marquee(stringResource(label)) },
            colors = removalButtonColors(),
        )
    }
}

/** Where a list scrolls to, marked while its rows are listed. */
internal class ScrollTarget {
    var index: Int? = null
}
