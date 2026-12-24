package app.organicmaps.wear.ui

import android.content.Context
import android.graphics.Typeface
import android.text.format.DateFormat
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.absoluteOffset
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Fill
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.text
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import app.organicmaps.wear.R
import app.organicmaps.wear.core.SidePanelNative
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.VoiceGuide
import java.io.File
import java.util.TimeZone
import java.util.concurrent.TimeUnit
import kotlin.math.abs
import kotlin.math.roundToInt
import kotlin.math.sqrt

/**
 * The panel on the left of the map during an outing, in place of the turn's banner, the bars and the arc: what is in it
 * is the core's choice ([SidePanel]), here it is only drawn, each thing always at its own height ([Slot]). A tap,
 * and the screen's main action without a touch, open the workout's cards and pages, which the handle at the bottom
 * tells; the phone's route, with none, the menu. The one bright line at its edge is filled from the bottom by the way
 * done along the route.
 */
@Composable
internal fun SidePanelView(state: AppState, panel: SidePanel, areNumbersCovered: Boolean, links: MapLinks) {
    val configuration = LocalConfiguration.current
    val edge = palette.panelEdge
    val done = palette.progressDone
    val hasPages = state.navigator.workout.isRunning
    val main = if (hasPages) rememberMainAction(R.string.details, links.route).modifier else Modifier
    val place =
        PanelPlace(
            configuration.screenWidthDp.toFloat(),
            configuration.screenHeightDp.toFloat(),
            panel.share.toFloat(),
            configuration.isScreenRound,
            // Over what covers the numbers too.
            hasTurn = panel.turn != null || panel.metersToRoute != null || areNumbersCovered,
        )
    // The sizes are shares of the screen: neither scaled as a small screen's lists are (WearApp), nor by the system's
    // font size.
    CompositionLocalProvider(LocalDensity provides Density(configuration.densityDpi / DPI_PER_DP, 1f)) {
        Box(
            Modifier
                .then(main)
                .fillMaxHeight()
                .fillMaxWidth(panel.share.toFloat())
                .overMap()
                .background(palette.panel)
                .drawBehind { drawEdge(panel, place, edge, done) }
                .clickable(
                    onClickLabel = stringResource(if (hasPages) R.string.details else R.string.menu),
                    role = Role.Button,
                    onClick = if (hasPages) links.route else links.menu,
                ),
        ) {
            val turn = state.shownTurn
            val shownTurn = panel.turn
            StateRow(panel, place)
            if (turn != null && shownTurn != null) TurnRows(turn, shownTurn, place)
            panel.metersToRoute?.let { OffRouteRows(it, place) }
            if (!areNumbersCovered) {
                MainRows(state, panel, place)
                LineRows(state, panel, place)
                if (hasPages) Handle(place)
            }
        }
    }
}

/**
 * Where the rows are, from the top down in shares of the screen's height: in the order and the proportions of the
 * reference (docs/wearables_research/screens/popka_side.png), but nearer to the middle, where the circle leaves them
 * room between their gaps ([PanelPlace]), and all at the right. For a text its capitals, not its line. Without a turn
 * (`free`) the large number is in the middle of the screen, where the panel is widest, the rest close around it.
 */
internal enum class Slot(private val withTurn: Span, private val free: Span) {
    // The heart rate, or in its place why the numbers are not of now.
    STATE(Span(0.169f, 0.201f), Span(0.353f, 0.400f)),
    ARROW(Span(0.238f, 0.350f)),
    TURN_DISTANCE(Span(0.381f, 0.424f)),
    MAIN(Span(0.468f, 0.580f), Span(0.444f, 0.556f)),
    UNIT(Span(0.600f, 0.629f), Span(0.576f, 0.605f)),
    LINE(Span(0.678f, 0.717f), Span(0.643f, 0.682f)),

    // Two lines in the place of one.
    FIRST_OF_TWO(Span(0.667f, 0.701f), Span(0.640f, 0.678f)),
    SECOND_OF_TWO(Span(0.728f, 0.762f), Span(0.706f, 0.744f)),
    HANDLE(Span(0.800f, 0.830f)),
    ;

    constructor(span: Span) : this(span, span)

    fun span(hasTurn: Boolean): Span = if (hasTurn) withTurn else free

    class Span(val top: Float, val bottom: Float)
}

/** The panel on a screen of the size in dp: the width the circle leaves a row at its height. */
internal class PanelPlace(
    val width: Float,
    val height: Float,
    val share: Float,
    val isRound: Boolean,
    val hasTurn: Boolean,
) {
    /** Of the line at the panel's edge. */
    val line: Float get() = width * LINE_SHARE

    fun span(slot: Slot): Slot.Span = slot.span(hasTurn)

    fun left(slot: Slot): Float {
        val gap = width * RIM_GAP
        if (!isRound) return gap
        val slot = span(slot)
        val far = maxOf(abs(slot.top - HALF), abs(slot.bottom - HALF)) * height
        val radius = width * HALF
        return gap + radius - sqrt((radius * radius - far * far).coerceAtLeast(0f))
    }

    val right: Float get() = width * (share - LINE_GAP) - line

    private companion object {
        const val HALF = 0.5f

        // What a row keeps free on its left, from the circle or the screen's side, and on its right, from the line.
        const val RIM_GAP = 0.03f
        const val LINE_GAP = 0.03f

        // 3 pixels of 384: 2 were hard to see.
        const val LINE_SHARE = 3f / 384
    }
}

private fun DrawScope.drawEdge(panel: SidePanel, place: PanelPlace, edge: Color, done: Color) {
    val width = place.line.dp.toPx()
    val x = size.width - width / 2
    val bottom = Offset(x, size.height)
    drawLine(edge, Offset(x, 0f), bottom, width)
    val share = panel.progress?.toFloat() ?: return
    // Of the line that is seen: within the circle.
    val half = place.width.dp.toPx() / 2
    val seen = if (place.isRound) sqrt(half * half - (half - x) * (half - x)) else size.height / 2
    val end = size.height / 2 + seen
    if (share > 0) drawLine(done, Offset(x, end - 2 * seen * share), bottom, width)
}

/** A row at the right end of the width its slot has between the gaps; what is given is that width. */
@Composable
private fun BoxScope.InSlot(
    place: PanelPlace,
    slot: Slot,
    modifier: Modifier = Modifier,
    content: @Composable (Dp) -> Unit,
) {
    val left = place.left(slot)
    val room = (place.right - left).dp
    val span = place.span(slot)
    val height = (place.height * (span.bottom - span.top)).dp
    Box(
        Modifier
            .align(Alignment.TopStart)
            .absoluteOffset(left.dp, (place.height * span.top).dp)
            .size(room, height)
            .then(modifier),
        contentAlignment = Alignment.CenterEnd,
    ) { content(room) }
}

// What is under the panel comes up from here.
@Composable
private fun BoxScope.Handle(place: PanelPlace) = InSlot(place, Slot.HANDLE) {
    Symbol(R.drawable.ic_expand_less, palette.secondaryText, (place.height * HANDLE_ICON).dp)
}

// The heart rate, or in its place, as heavy, why the numbers are not of now; with neither nothing keeps the place.
@Composable
private fun BoxScope.StateRow(panel: SidePanel, place: PanelPlace) = InSlot(place, Slot.STATE) { room ->
    val sign = (place.height * if (place.hasTurn) STATE_SIGN else FREE_STATE_SIGN).dp
    when (panel.state) {
        SidePanel.State.CURRENT ->
            panel.heartRate?.let {
                val text = it.roundToInt().toString()
                val title = stringResource(Metric.HEART_RATE.title)
                val size = place.text(if (place.hasTurn) HEART_TEXT else FREE_HEART_TEXT)
                val color = panel.heartZone?.let(::zoneColor) ?: palette.heart
                Box(Modifier.told("$title, $text"), contentAlignment = Alignment.CenterEnd) {
                    NumberWithSign(text, size, palette.primaryText, R.drawable.ic_heart_filled to color, room)
                }
            }

        SidePanel.State.POSITION_LOST -> StateSign(sign * ROUND_SIGN, margin = 1f / 24) { NoPositionSign(it) }

        SidePanel.State.PAUSED -> StateSign(sign, margin = 5f / 24, side = 6f / 24) { PausedSign(isAuto = false, it) }

        SidePanel.State.AUTO_PAUSED -> StateSign(sign * ROUND_SIGN, margin = 2f / 24) { PausedSign(isAuto = true, it) }
    }
}

// As high as given without the icon's own margins, which are of its size: the one at its side is let over the gap.
@Composable
private fun StateSign(height: Dp, margin: Float, side: Float = margin, icon: @Composable (Dp) -> Unit) {
    val size = height / (1 - 2 * margin)
    Box(Modifier.absoluteOffset(x = size * side).requiredSize(size)) { icon(size) }
}

// A bare arrow; near, or just told, it and its distance are larger.
@Composable
private fun BoxScope.TurnRows(turn: NavigationState, shown: SidePanel.Turn, place: PanelPlace) {
    val scale = if (shown.isEmphasised) EMPHASIS else 1f
    val context = LocalContext.current
    val direction = remember(turn.turn, turn.roundaboutExit) { lazy { turnText(context, turn) } }
    InSlot(place, Slot.ARROW, Modifier.clearAndSetSemantics { contentDescription = direction.value }) {
        val size = (place.height * TURN_ICON * scale).dp
        Row(verticalAlignment = Alignment.Bottom) {
            if (turn.roundaboutExit > 0) {
                PanelText(turn.roundaboutExit.toString(), place.text(EXIT_TEXT), palette.primaryText)
            }
            // The icon's own margin is let over the gap.
            Symbol(turn.turn.icon, palette.turnArrow, size, Modifier.absoluteOffset(x = size * TURN_ICON_MARGIN))
        }
    }
    if (!shown.isDistanceShown) return
    InSlot(place, Slot.TURN_DISTANCE) { room ->
        PanelText(PlaceTexts.distance(shown.meters), place.text(TURN_TEXT * scale), palette.primaryText, room)
    }
}

// In the turn's place: the route is this far.
@Composable
private fun BoxScope.OffRouteRows(meters: Double, place: PanelPlace) {
    val text = stringResource(R.string.watch_off_route)
    InSlot(place, Slot.ARROW, Modifier.clearAndSetSemantics { contentDescription = text }) {
        val size = (place.height * TURN_ICON).dp
        Symbol(R.drawable.ic_error, palette.danger, size, Modifier.absoluteOffset(x = size * TURN_ICON_MARGIN))
    }
    InSlot(place, Slot.TURN_DISTANCE) { room ->
        PanelText(PlaceTexts.distance(meters), place.text(TURN_TEXT), palette.primaryText, room)
    }
}

// The largest text of the screen, its unit small under it; to the route's start in the color of the way there.
@Composable
private fun BoxScope.MainRows(state: AppState, panel: SidePanel, place: PanelPlace) {
    val (number, unit) = splitUnit(fieldText(state, panel.main))
    val isToStart = panel.isToStart && panel.main.metric == Metric.REMAINING_DISTANCE
    val color = if (isToStart) palette.approach else palette.primaryText
    // Mixed with the panel, not let through: a transparent outline would show over the digits.
    val dimmed = color.copy(alpha = DIMMED_ALPHA).compositeOver(palette.panel)
    InSlot(place, Slot.MAIN, Modifier.told(fieldDescription(state, panel, panel.main))) { room ->
        // A distance has the size of its three digits all the way.
        val isDistance = panel.main.metric == Metric.REMAINING_DISTANCE && number.length <= DISTANCE.length
        val widest = if (isDistance) DISTANCE else number
        val style = rememberFit(widest, place.text(MAIN_TEXT), room, PanelFont.natural)
        PanelText(number, style, if (panel.state != SidePanel.State.CURRENT) dimmed else color)
    }
    if (unit.isNotEmpty()) {
        InSlot(
            place,
            Slot.UNIT,
            Modifier.clearAndSetSemantics {
            },
        ) { room -> PanelText(unit, place.text(UNIT_TEXT), palette.secondaryText, room) }
    }
}

// What is under the large number, warm: one line, or two smaller ones.
@Composable
private fun BoxScope.LineRows(state: AppState, panel: SidePanel, place: PanelPlace) {
    val isSingle = panel.lines.size == 1
    val slots = if (isSingle) listOf(Slot.LINE) else listOf(Slot.FIRST_OF_TWO, Slot.SECOND_OF_TWO)
    panel.lines.zip(slots).forEach { (field, slot) ->
        val isLeftToStart = panel.isToStart && field.metric == Metric.REMAINING_DISTANCE
        val icon =
            when {
                isLeftToStart -> R.drawable.ic_route_start
                field.metric == Metric.REMAINING_DISTANCE -> R.drawable.ic_route_finish
                field.metric == Metric.ARRIVAL -> R.drawable.ic_operating_hours
                field.metric == Metric.DISTANCE -> R.drawable.ic_track
                else -> R.drawable.ic_climb
            }
        val color = if (isLeftToStart) palette.approach else palette.accent
        InSlot(place, slot, Modifier.told(fieldDescription(state, panel, field))) { room ->
            val size = place.text(if (isSingle || !place.hasTurn) LINE_TEXT else TWO_LINES_TEXT)
            NumberWithSign(fieldText(state, field), size, color, icon to color, room)
        }
    }
}

// For a screen reader the row is one text, in place of its bare number and sign.
private fun Modifier.told(text: String) = clearAndSetSemantics { contentDescription = text }

@Composable
private fun fieldDescription(state: AppState, panel: SidePanel, field: SidePanel.Field): String =
    stringResource(panel.title(field)) + ", " + fieldText(state, field)

/** What the field is; on the approach the way left is to the route's start. */
internal fun SidePanel.title(field: SidePanel.Field): Int =
    if (isToStart && field.metric == Metric.REMAINING_DISTANCE) R.string.watch_to_start else field.metric.title

// The turn as the voice says it.
private fun turnText(context: Context, turn: NavigationState): String =
    SidePanelNative.nativeTurnText(VoiceGuide.wordsLocale(context), turn.turn.ordinal, turn.roundaboutExit)

// The sign on the right, where it stays as the digits change.
@Composable
private fun NumberWithSign(text: String, size: TextUnit, color: Color, sign: Pair<Int, Color>, room: Dp) {
    val signSize = with(LocalDensity.current) { size.toDp() } * SIGN_SHARE
    Row(horizontalArrangement = Arrangement.spacedBy(SIGN_GAP), verticalAlignment = Alignment.CenterVertically) {
        PanelText(text, size, color, room - signSize - SIGN_GAP)
        Symbol(sign.first, sign.second, signSize)
    }
}

// The icons leave a margin around what they show: over the slot's height.
@Composable
private fun Symbol(icon: Int, color: Color, size: Dp, modifier: Modifier = Modifier) =
    Icon(painterResource(icon), contentDescription = null, tint = color, modifier = modifier.requiredSize(size))

@Composable
private fun PanelPlace.text(share: Float): TextUnit = with(LocalDensity.current) { (height * share).dp.toSp() }

/**
 * The style [text] fits the room in: of a narrower face of [families], then smaller, never squeezed. By how many digits
 * it has, not by which, so that it does not change as they count.
 */
@Composable
private fun rememberFit(
    text: String,
    size: TextUnit,
    room: Dp,
    families: List<FontFamily> = PanelFont.families,
): TextStyle {
    val measurer = rememberTextMeasurer()
    val density = LocalDensity.current
    val measured = text.map { if (it.isDigit()) '0' else it }.joinToString("")
    return remember(measured, size, room, density, families) {
        fun style(family: FontFamily, size: TextUnit) =
            TextStyle(fontFamily = family, fontSize = size, letterSpacing = size * OUTLINE / 2)
        val available = with(density) { room.toPx() }
        fun width(style: TextStyle) = measurer.measure(measured, style, maxLines = 1).size.width
        families.map { style(it, size) }.firstOrNull { width(it) <= available }
            ?: families.last().let { style(it, size * (available / width(style(it, size)))) }
    }
}

@Composable
private fun PanelText(text: String, size: TextUnit, color: Color, room: Dp = Dp.Infinity) =
    PanelText(text, rememberFit(text, size, room), color)

/** A line of the panel, heavy and round, as high as its capitals. */
@Composable
private fun PanelText(text: String, style: TextStyle, color: Color) {
    val measurer = rememberTextMeasurer()
    val density = LocalDensity.current
    val layout = remember(text, style, density) { measurer.measure(text, style, maxLines = 1) }
    val (width, height) = with(density) { layout.size.width.toDp() to (style.fontSize.toPx() * CAPITALS_SHARE).toDp() }
    Spacer(
        Modifier
            .requiredSize(width, height)
            .semantics { this.text = AnnotatedString(text) }
            .drawBehind {
                val at = Offset(0f, this.size.height - layout.firstBaseline)
                val stroke = Stroke(style.fontSize.toPx() * OUTLINE, join = StrokeJoin.Round, cap = StrokeCap.Round)
                // The style told in both: a layout keeps the last one drawn with.
                drawText(layout, color, at, drawStyle = Fill)
                drawText(layout, color, at, drawStyle = stroke)
            },
    )
}

// The watch's face with round ends where it has one (Wear OS 6; no family of the system names it), else its usual one;
// from the widest to the narrowest.
private object PanelFont {
    private val file =
        File("/product/fonts/Wear-GoogleSansFlex-Regular.ttf").takeIf(File::canRead)
            ?: File("/system/fonts/Roboto-Regular.ttf")

    // An axis the font has not is passed over; a watch without either file has its own bold.
    val families: List<FontFamily> =
        (100 downTo 75 step 5).map { width ->
            val axes = "'wght' 800, 'ROND' 100, 'wdth' $width"
            val typeface = file.takeIf(File::canRead)?.let {
                Typeface.Builder(it).setFontVariationSettings(axes).build()
            }
            FontFamily(typeface ?: Typeface.DEFAULT_BOLD)
        }

    // The large number's: of its own width only.
    val natural: List<FontFamily> = families.take(1)
}

/** The metric with its unit, from the value the core gave; a dash when it is not known. */
@Composable
private fun fieldText(state: AppState, field: SidePanel.Field): String {
    val value = field.value ?: return WorkoutTexts.NOTHING
    val context = LocalContext.current
    return when (field.metric) {
        Metric.AVERAGE_SPEED ->
            SidePanelNative.nativeSpeedText(value) + " " +
                WorkoutTexts.speedUnit(context, state.settings.imperialUnits)

        Metric.ASCENT, Metric.REMAINING_ASCENT -> PlaceTexts.altitudeValue(value)

        Metric.ARRIVAL -> {
            val arrival = rememberSecond() + (value * MS_PER_S).toLong()
            SidePanelNative.nativeArrivalText(
                TimeUnit.MILLISECONDS.toSeconds(arrival),
                TimeUnit.MILLISECONDS.toSeconds(TimeZone.getDefault().getOffset(arrival).toLong()).toInt(),
                DateFormat.is24HourFormat(context),
            )
        }

        else -> PlaceTexts.distance(value)
    }
}

/** "7.8 km" as its number and its unit, whichever space is between them; without one, the text whole. */
internal fun splitUnit(text: String): Pair<String, String> {
    val space = text.indexOfLast { it.isWhitespace() || it == NARROW_SPACE }
    return if (space < 0) text to "" else text.substring(0, space) to text.substring(space + 1)
}

private const val DPI_PER_DP = 160f
private const val MS_PER_S = 1000.0
private const val NARROW_SPACE = '\u202F'

// Of the screen's height, measured as the slots are: the texts by their font's size, the icons with their margins.
private const val HEART_TEXT = 0.045f
private const val FREE_HEART_TEXT = 0.066f
private const val STATE_SIGN = 0.060f
private const val FREE_STATE_SIGN = 0.075f
private const val HANDLE_ICON = 0.1f
private const val TURN_ICON = 0.142f
private const val TURN_ICON_MARGIN = 0.12f
private const val TURN_TEXT = 0.054f
private const val EXIT_TEXT = 0.045f
private const val MAIN_TEXT = 0.158f
private const val UNIT_TEXT = 0.041f
private const val LINE_TEXT = 0.055f
private const val TWO_LINES_TEXT = 0.048f
private const val EMPHASIS = 1.15f
private const val DISTANCE = "000"

// Of a pause's bars: a round sign as high looks smaller.
private const val ROUND_SIGN = 1.15f

// The sign beside a number, of the size of its text.
private const val SIGN_SHARE = 0.92f
private val SIGN_GAP = 2.dp

// Of the font's size: its capitals and digits, and the outline that makes them heavier and rounder.
private const val CAPITALS_SHARE = 0.711f
private const val OUTLINE = 0.03f
private const val DIMMED_ALPHA = 0.45f
