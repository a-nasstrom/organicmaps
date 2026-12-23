package app.organicmaps.wear.ui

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
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.text
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextGeometricTransform
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import app.organicmaps.wear.R
import app.organicmaps.wear.core.SidePanelNative
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.NavigationState
import java.io.File
import java.util.TimeZone
import java.util.concurrent.TimeUnit
import kotlin.math.abs
import kotlin.math.roundToInt
import kotlin.math.sqrt

/**
 * The panel on the left of the map during an outing, in place of the turn's banner, the bars and the arc: what is in it
 * is the core's choice ([SidePanel]), here it is only drawn, each thing always at its own height ([Slot]). A tap opens
 * the menu; the screen's main action without a touch, the workout's pages. The one bright line at its edge is filled
 * from the bottom by the way done along the route.
 */
@Composable
internal fun SidePanelView(state: AppState, panel: SidePanel, onMenu: () -> Unit, onPages: () -> Unit) {
    val configuration = LocalConfiguration.current
    val edge = palette.panelEdge
    val done = palette.route
    val main =
        if (state.navigator.workout.isRunning) rememberMainAction(R.string.details, onPages).modifier else Modifier
    val place =
        PanelPlace(
            configuration.screenWidthDp.toFloat(),
            configuration.screenHeightDp.toFloat(),
            panel.share.toFloat(),
            configuration.isScreenRound,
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
                .clickable(onClickLabel = stringResource(R.string.menu), role = Role.Button, onClick = onMenu),
        ) {
            val turn = state.shownTurn
            val shownTurn = panel.turn
            TopRow(panel, place, if (shownTurn != null) Slot.TOP else Slot.TOP_WITHOUT_TURN)
            if (turn != null && shownTurn != null) TurnRows(turn, shownTurn, place)
            // Under a place's card the numbers make way; the turn over it stays seen.
            if (!state.showsPlaceCard) {
                MainRows(state, panel, place)
                LineRows(state, panel, place)
            }
        }
    }
}

/**
 * Where the rows are, from the top down in shares of the screen's height: measured on the round reference
 * (docs/wearables_research/screens/popka_side.png). For a text its capitals, not its line.
 */
internal enum class Slot(val top: Float, val bottom: Float) {
    TOP(0.115f, 0.155f),
    TOP_WITHOUT_TURN(0.34f, 0.38f),
    ARROW(0.19f, 0.312f),
    TURN_DISTANCE(0.356f, 0.401f),
    MAIN(0.479f, 0.625f),
    UNIT(0.648f, 0.680f),
    LINE_ICON(0.725f, 0.769f),
    LINE(0.798f, 0.845f),

    // Two lines in the place of one and its icon, higher up: the circle narrows there.
    FIRST_OF_TWO(0.720f, 0.756f),
    SECOND_OF_TWO(0.786f, 0.822f),
}

/** The panel on a screen of the size in dp: the width the circle leaves a row at its height. */
internal class PanelPlace(val width: Float, val height: Float, val share: Float, val isRound: Boolean) {
    /** Of the line at the panel's edge. */
    val line: Float get() = width * LINE_SHARE

    fun left(slot: Slot): Float {
        val margin = width * MARGIN_SHARE
        if (!isRound) return margin
        val far = maxOf(abs(slot.top - HALF), abs(slot.bottom - HALF)) * height
        val radius = width * HALF
        return margin + radius - sqrt((radius * radius - far * far).coerceAtLeast(0f))
    }

    val right: Float get() = width * (share - MARGIN_SHARE) - line

    private companion object {
        const val HALF = 0.5f
        const val MARGIN_SHARE = 0.01f

        // 2 pixels of the reference's 466.
        const val LINE_SHARE = 2f / 466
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

/** A row in the middle of the width the circle leaves in its slot; what is given is that width. */
@Composable
private fun BoxScope.InSlot(place: PanelPlace, slot: Slot, content: @Composable (Dp) -> Unit) {
    val left = place.left(slot)
    val room = (place.right - left).dp
    val height = (place.height * (slot.bottom - slot.top)).dp
    Box(
        Modifier.align(Alignment.TopStart).absoluteOffset(left.dp, (place.height * slot.top).dp).size(room, height),
        contentAlignment = Alignment.Center,
    ) { content(room) }
}

// The heart rate, or in its place why the numbers are not of now.
@Composable
private fun BoxScope.TopRow(panel: SidePanel, place: PanelPlace, slot: Slot) = InSlot(place, slot) { room ->
    val sign = (place.height * STATE_SIGN).dp
    when (panel.state) {
        SidePanel.State.CURRENT ->
            panel.heartRate?.let {
                val heart = (place.height * HEART).dp
                Row(
                    horizontalArrangement = Arrangement.spacedBy(HEART_GAP),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Symbol(R.drawable.ic_heart_filled, palette.heart, heart)
                    val size = place.text(HEART_TEXT)
                    PanelText(it.roundToInt().toString(), size, palette.primaryText, room - heart - HEART_GAP)
                }
            }

        SidePanel.State.POSITION_LOST -> Box(Modifier.requiredSize(sign)) { NoPositionSign(sign) }

        SidePanel.State.PAUSED, SidePanel.State.AUTO_PAUSED ->
            Box(Modifier.requiredSize(sign)) { PausedSign(panel.state == SidePanel.State.AUTO_PAUSED, sign) }
    }
}

// A bare arrow in the route's color; near, or just told, it and its distance are larger.
@Composable
private fun BoxScope.TurnRows(turn: NavigationState, shown: SidePanel.Turn, place: PanelPlace) {
    val scale = if (shown.isEmphasised) EMPHASIS else 1f
    InSlot(place, Slot.ARROW) {
        Symbol(turn.turn.icon, palette.route, (place.height * TURN_ICON * scale).dp)
        if (turn.roundaboutExit > 0) {
            Box(Modifier.align(Alignment.BottomEnd)) {
                PanelText(turn.roundaboutExit.toString(), place.text(EXIT_TEXT), palette.primaryText)
            }
        }
    }
    if (!shown.isDistanceShown) return
    InSlot(place, Slot.TURN_DISTANCE) { room ->
        PanelText(PlaceTexts.distance(shown.meters), place.text(TURN_TEXT * scale), palette.primaryText, room)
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
    InSlot(place, Slot.MAIN) { room ->
        PanelText(number, place.text(MAIN_TEXT), if (panel.isMainDimmed) dimmed else color, room)
    }
    if (unit.isNotEmpty()) {
        InSlot(place, Slot.UNIT) { room -> PanelText(unit, place.text(UNIT_TEXT), palette.secondaryText, room) }
    }
}

// What is under the large number, warm: one number under its symbol, two each beside its own.
@Composable
private fun BoxScope.LineRows(state: AppState, panel: SidePanel, place: PanelPlace) {
    val lines = panel.lines.map { field ->
        val isLeftToStart = panel.isToStart && field.metric == Metric.REMAINING_DISTANCE
        val icon =
            when {
                isLeftToStart -> R.drawable.ic_route_start
                field.metric == Metric.REMAINING_DISTANCE -> R.drawable.ic_route_finish
                field.metric == Metric.ARRIVAL -> R.drawable.ic_operating_hours
                field.metric == Metric.DISTANCE -> R.drawable.ic_track
                else -> R.drawable.ic_climb
            }
        Triple(icon, fieldText(state, field), if (isLeftToStart) palette.approach else palette.accent)
    }
    lines.singleOrNull()?.let { (icon, text, color) ->
        InSlot(place, Slot.LINE_ICON) { Symbol(icon, color, (place.height * LINE_ICON).dp) }
        InSlot(place, Slot.LINE) { room -> PanelText(text, place.text(LINE_TEXT), color, room) }
        return
    }
    lines.zip(listOf(Slot.FIRST_OF_TWO, Slot.SECOND_OF_TWO)).forEach { (line, slot) ->
        val (icon, text, color) = line
        InSlot(place, slot) { room ->
            val size = (place.height * TWO_LINES_ICON).dp
            Row(
                horizontalArrangement = Arrangement.spacedBy(LINE_GAP),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Symbol(icon, color, size)
                PanelText(text, place.text(TWO_LINES_TEXT), color, room - size - LINE_GAP)
            }
        }
    }
}

// The icons leave a margin around what they show: over the slot's height.
@Composable
private fun Symbol(icon: Int, color: Color, size: Dp) =
    Icon(painterResource(icon), contentDescription = null, tint = color, modifier = Modifier.requiredSize(size))

@Composable
private fun PanelPlace.text(share: Float): TextUnit = with(LocalDensity.current) { (height * share).dp.toSp() }

/**
 * A line of the panel, heavy and round, as high as its capitals. In a narrow room the digits are narrower, never lower:
 * by how many they are, not by which, so that they do not change as they count.
 */
@Composable
private fun PanelText(text: String, size: TextUnit, color: Color, room: Dp = Dp.Infinity) {
    val measurer = rememberTextMeasurer()
    val density = LocalDensity.current
    val widest = text.map { if (it.isDigit()) '0' else it }.joinToString("")
    val style =
        remember(widest, size, room, density) {
            val styles = PanelFont.families.map {
                TextStyle(
                    fontFamily = it,
                    fontSize = size,
                    letterSpacing =
                        size * OUTLINE / 2,
                )
            }
            val available = with(density) { room.toPx() }
            fun width(style: TextStyle) = measurer.measure(widest, style, maxLines = 1).size.width
            styles.firstOrNull { width(it) <= available } ?: styles.last().let {
                // The usual face narrows little by itself: squeezed for the rest.
                it.copy(textGeometricTransform = TextGeometricTransform(scaleX = available / width(it)))
            }
        }
    val layout = remember(text, style, density) { measurer.measure(text, style, maxLines = 1) }
    val (width, height) = with(density) { layout.size.width.toDp() to (size.toPx() * CAPITALS_SHARE).toDp() }
    Spacer(
        Modifier
            .requiredSize(width, height)
            .semantics { this.text = AnnotatedString(text) }
            .drawBehind {
                val at = Offset(0f, this.size.height - layout.firstBaseline)
                val stroke = Stroke(size.toPx() * OUTLINE, join = StrokeJoin.Round, cap = StrokeCap.Round)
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
        (100 downTo 50 step 5).map { width ->
            val axes = "'wght' 800, 'ROND' 100, 'wdth' $width"
            val typeface = file.takeIf(File::canRead)?.let {
                Typeface.Builder(it).setFontVariationSettings(axes).build()
            }
            FontFamily(typeface ?: Typeface.DEFAULT_BOLD)
        }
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
private const val HEART = 0.042f
private const val HEART_TEXT = 0.052f
private const val STATE_SIGN = 0.075f
private const val TURN_ICON = 0.17f
private const val TURN_TEXT = 0.063f
private const val EXIT_TEXT = 0.05f
private const val MAIN_TEXT = 0.206f
private const val UNIT_TEXT = 0.045f
private const val LINE_ICON = 0.065f
private const val LINE_TEXT = 0.066f
private const val TWO_LINES_ICON = 0.05f
private const val TWO_LINES_TEXT = 0.051f
private const val EMPHASIS = 1.15f
private val HEART_GAP = 2.dp
private val LINE_GAP = 1.dp

// Of the font's size: its capitals and digits, and the outline that makes them heavier and rounder.
private const val CAPITALS_SHARE = 0.711f
private const val OUTLINE = 0.03f
private const val DIMMED_ALPHA = 0.45f
