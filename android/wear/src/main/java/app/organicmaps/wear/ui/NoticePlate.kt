package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextMeasurer
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.map.MapIcon
import kotlin.math.ceil

/** Above the cards, which a notice must leave their room: in one line. */
internal val LocalNoticeOneLine = staticCompositionLocalOf { false }

/** A spinner without an icon; in the text's color without its own; turned by degrees; of a place, the map's. */
internal class Sign(val icon: Int?, val color: Color? = null, val rotation: Float = 0f, val mapIcon: MapIcon? = null)

/** A number after a notice's words, never running with them nor cut (V-45); [widest] keeps its place as it changes. */
internal class NoticeValue(val text: String, val widest: List<String> = emptyList())

/** How a notice's words are laid out, [scale] of their size. */
internal data class NoticeForm(
    val text: String,
    val scale: Float,
    /** Of the words, in pixels; null for a line that runs across all it is given. */
    val width: Int?,
    val lines: Int = 1,
    val hasSign: Boolean = true,
    /** The sign and the number over the words, else beside them in the middle of the height. */
    val isSignOver: Boolean = false,
) {
    val isLow get() = lines == 1 && !isSignOver
}

/** What a notice may take, in pixels: [sign] and [number] beside the words, 0 without them. */
internal class NoticeRoom(
    private val width: Int,
    private val sign: Int,
    private val number: Int,
    private val gap: Int,
    /** At the sides of a plate of one line, whose ends are round. */
    private val lowMargin: Int,
    private val margin: Int,
) {
    /** The width of a text in this scale in just so many lines within so many pixels, null when it does not fit. */
    fun interface Words {
        fun width(text: String, scale: Float, maxWidth: Int, lines: Int): Int?
    }

    /**
     * As on watchOS (StatusPanel), the largest words first: in a row, in one line, then in two; with a number it and
     * the sign over the words, without one the words alone; the same smaller; running.
     */
    fun form(texts: List<String>, isOneLine: Boolean, words: Words): NoticeForm = texts.firstNotNullOfOrNull { text ->
        if (isOneLine) {
            // The only line has to hold all: the number too gets smaller.
            FIT_SCALES.firstNotNullOfOrNull { inRow(text, Size(it, 1), it, words) }
        } else {
            sized(text, LARGE, words) ?: SMALL.firstNotNullOfOrNull { sized(text, listOf(it), words) }
        }
    } ?: NoticeForm(texts.last(), 1f, width = null, isSignOver = !isOneLine && sign > 0 && number > 0)

    private fun sized(text: String, scales: List<Float>, words: Words): NoticeForm? {
        val sizes = scales.map { Size(it, 1) } + scales.map { Size(it, 2) }
        return sizes.firstNotNullOfOrNull { inRow(text, it, numberScale = 1f, words) } ?: when {
            sign == 0 -> null
            number > 0 -> scales.firstNotNullOfOrNull { under(text, it, words) }
            else -> sizes.firstNotNullOfOrNull { alone(text, it, words) }
        }
    }

    private fun inRow(text: String, size: Size, numberScale: Float, words: Words): NoticeForm? {
        val (scale, lines) = size
        val room = room(lines) - withGap(sign) - withGap(ceil(number * numberScale).toInt())
        return words.width(text, scale, room, lines)?.let { NoticeForm(text, scale, it, lines) }
    }

    private fun under(text: String, scale: Float, words: Words): NoticeForm? {
        if (sign + withGap(number) > room(2)) return null
        return words.width(text, scale, room(2), 1)?.let { NoticeForm(text, scale, it, isSignOver = true) }
    }

    private fun alone(text: String, size: Size, words: Words): NoticeForm? {
        val (scale, lines) = size
        return words.width(text, scale, room(lines), lines)
            ?.let { NoticeForm(text, scale, it, lines, hasSign = false) }
    }

    private fun withGap(part: Int) = if (part > 0) part + gap else 0

    private fun room(lines: Int) = width - 2 * if (lines == 1) lowMargin else margin

    private data class Size(val scale: Float, val lines: Int)

    private companion object {
        /** A line smaller than this is worse than two. */
        const val ONE_LINE_SCALE = 0.9f

        val LARGE = FIT_SCALES.filter { it >= ONE_LINE_SCALE }
        val SMALL = FIT_SCALES.filter { it < ONE_LINE_SCALE }
    }
}

/**
 * A notice of the outing, as wide as its words: a capsule in one line, with its corners in two. The first of its
 * [texts] that fits, without a [sign] where the words need the room.
 */
@Composable
internal fun StatusPanel(texts: List<String>, sign: Sign?, color: Color, value: NoticeValue? = null) {
    val isOneLine = LocalNoticeOneLine.current
    val style = MaterialTheme.typography.labelMedium.copy(color = palette.noticeText)
    val measurer = rememberTextMeasurer()
    val density = LocalDensity.current
    BoxWithConstraints {
        val width = constraints.maxWidth
        val form =
            remember(texts, sign == null, value?.text, style, density, width, isOneLine) {
                val number = value?.let { measurer.widthOf(it, style) }
                density.room(width, sign != null, number).form(texts, isOneLine, measurer.words(style))
            }
        val words = style.copy(fontSize = style.fontSize * form.scale)
        val numbers = (if (isOneLine) words else style).copy(fontFeatureSettings = TABULAR_DIGITS)
        Plate(color, form.isLow) {
            if (form.isSignOver) {
                Column {
                    NoticeRow {
                        sign?.let { SignView(it) }
                        value?.let { Number(it, numbers, Alignment.CenterStart) }
                    }
                    Words(form, words)
                }
            } else {
                NoticeRow {
                    if (form.hasSign) sign?.let { SignView(it) }
                    Words(form, words, if (form.width == null) Modifier.weight(1f) else Modifier)
                    value?.let { Number(it, numbers, Alignment.CenterEnd) }
                }
            }
        }
    }
}

/** A notice's sign alone, its words said. */
@Composable
internal fun SignPanel(sign: Sign, color: Color, modifier: Modifier) {
    Plate(color, isLow = true, modifier) { SignView(sign) }
}

private fun Density.room(width: Int, hasSign: Boolean, number: Int?) = NoticeRoom(
    width,
    sign = if (hasSign) STATUS_ICON.roundToPx() else 0,
    number = number ?: 0,
    gap = GAP.roundToPx(),
    lowMargin = LOW_MARGIN.roundToPx(),
    margin = MARGIN.roundToPx(),
)

private fun TextMeasurer.widthOf(value: NoticeValue, style: TextStyle): Int {
    val digits = style.copy(fontFeatureSettings = TABULAR_DIGITS)
    return (value.widest + value.text).maxOf { measure(it, digits, maxLines = 1).size.width }
}

// Whole words: one wider than the line is broken, which is no overflow.
private fun TextMeasurer.words(style: TextStyle) = NoticeRoom.Words { text, scale, maxWidth, lines ->
    if (maxWidth <= 0) return@Words null
    val size = style.copy(fontSize = style.fontSize * scale)
    val measured = measure(text, size, maxLines = lines, constraints = Constraints(maxWidth = maxWidth))
    if (measured.lineCount != lines || measured.hasVisualOverflow) return@Words null
    if (measured.multiParagraph.intrinsics.minIntrinsicWidth > maxWidth) return@Words null
    val widest = (0 until measured.lineCount).maxOf { measured.getLineRight(it) - measured.getLineLeft(it) }
    // A pixel for the rounding of the letters' places.
    (ceil(widest).toInt() + 1).coerceAtMost(maxWidth)
}

@Composable
private fun NoticeRow(content: @Composable RowScope.() -> Unit) = Row(
    verticalAlignment = Alignment.CenterVertically,
    horizontalArrangement = Arrangement.spacedBy(GAP),
    content = content,
)

// As high as its lines in every language: a taller script's margins would lay the plate over the position.
@Composable
private fun Words(form: NoticeForm, style: TextStyle, modifier: Modifier = Modifier) {
    val room = modifier.lineHeight(style, form.lines)
    val width = form.width ?: return Marquee(form.text, room, style)
    Text(form.text, room.width(with(LocalDensity.current) { width.toDp() }), style = style, maxLines = form.lines)
}

@Composable
private fun Number(value: NoticeValue, style: TextStyle, alignment: Alignment) {
    Box(Modifier.lineHeight(style), contentAlignment = alignment) {
        value.widest.forEach { Text(it, Modifier.alpha(0f).clearAndSetSemantics {}, style = style, maxLines = 1) }
        Text(value.text, style = style, maxLines = 1, softWrap = false)
    }
}

@Composable
private fun SignView(sign: Sign) {
    if (sign.mapIcon != null) return MapGlyphView(sign.mapIcon, STATUS_ICON, palette.noticeText)
    if (sign.icon == null) return Waiting(Modifier.size(STATUS_ICON), strokeWidth = 2.dp)
    Icon(
        painterResource(sign.icon),
        contentDescription = null,
        tint = sign.color ?: palette.noticeText,
        modifier = Modifier.size(STATUS_ICON).rotate(sign.rotation),
    )
}

// A tap on it is of the notice, not of the map under it, where it dropped a pin.
@Composable
private fun Plate(color: Color, isLow: Boolean, modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    val height = if (LocalNoticeOneLine.current) Modifier.height(ONE_LINE_HEIGHT) else Modifier.heightIn(PANEL_HEIGHT)
    // Of one line's height: in two lines the corners stay.
    val shape = RoundedCornerShape(PANEL_HEIGHT / 2)
    // The dark one melts into a dark map and into the cards.
    val edge = if (color == palette.noticeSurface) Modifier.border(1.dp, palette.panelEdge, shape) else Modifier
    Box(
        modifier
            .overMap()
            .keepTouches()
            // The words and the number are read as one.
            .semantics(mergeDescendants = true) {}
            .then(height)
            .background(color, shape)
            .then(edge)
            .padding(horizontal = if (isLow) LOW_MARGIN else MARGIN, vertical = VERTICAL_MARGIN),
        contentAlignment = Alignment.Center,
    ) { content() }
}

private const val TABULAR_DIGITS = "tnum"
private val PANEL_HEIGHT = 32.dp
private val ONE_LINE_HEIGHT = 28.dp
private val LOW_MARGIN = 10.dp
private val MARGIN = 8.dp
private val VERTICAL_MARGIN = 3.dp
private val GAP = 6.dp
private val STATUS_ICON = 18.dp
