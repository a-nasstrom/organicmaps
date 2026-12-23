package app.organicmaps.wear.ui

import android.text.format.DateFormat
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Fill
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.layout.layoutId
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.text
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.TextMeasurer
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.wear.compose.material3.Icon
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Metric
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.arrivalDayMark
import java.util.Date
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.roundToInt
import kotlin.math.sqrt

/**
 * The panel on the left of the map during an outing, in place of the turn's banner, the bars and the arc: what is in it
 * is the core's choice ([SidePanel]), here it is only drawn. A tap opens the menu; the screen's main action without a
 * touch, the workout's pages. The bright line at its edge is the way done along the route.
 */
@Composable
internal fun SidePanelView(state: AppState, panel: SidePanel, onMenu: () -> Unit, onPages: () -> Unit) {
    val configuration = LocalConfiguration.current
    val isRound = configuration.isScreenRound
    val edge = palette.panelEdge
    val done = palette.route
    val main =
        if (state.navigator.workout.isRunning) rememberMainAction(R.string.details, onPages).modifier else Modifier
    // The core counts in the screen's own dp, not in the ones a small screen's lists are scaled by (WearApp), nor by
    // the system's font size: what does not fit is absent by its rule, and nothing is drawn smaller.
    CompositionLocalProvider(LocalDensity provides Density(configuration.densityDpi / DPI_PER_DP, 1f)) {
        Box(
            Modifier
                .then(main)
                .fillMaxHeight()
                .fillMaxWidth(panel.share.toFloat())
                .overMap()
                .background(palette.panel)
                .drawBehind { drawEdge(panel, isRound, edge, done) }
                .clickable(onClickLabel = stringResource(R.string.menu), role = Role.Button, onClick = onMenu),
        ) {
            Rows(isRound, panel.share.toFloat()) {
                TopRow(panel)
                state.shownTurn?.let { turn -> panel.turn?.let { TurnRow(turn, it) } }
                // Under a place's card the numbers make way, in their places; the turn over it stays seen.
                val shown = Modifier.alpha(if (state.showsPlaceCard) 0f else 1f)
                MainRows(state, panel, shown)
                panel.accent?.let { AccentRows(state, it, panel.isToStart, shown) }
            }
        }
    }
}

// The line between the panel and the map, filled from the bottom by the way done; within the circle where it is seen.
private fun DrawScope.drawEdge(panel: SidePanel, isRound: Boolean, edge: Color, done: Color) {
    val width = EDGE_WIDTH.toPx()
    val x = size.width - width / 2
    val radius = size.width / panel.share.toFloat() / 2
    val half = if (isRound) sqrt(radius * radius - (radius - x) * (radius - x)) else size.height / 2
    val bottom = Offset(x, size.height / 2 + half)
    drawLine(edge, Offset(x, size.height / 2 - half), bottom, width)
    val share = panel.progress?.toFloat() ?: return
    if (share > 0) drawLine(done, bottom, bottom.copy(y = bottom.y - 2 * half * share), DONE_WIDTH.toPx())
}

/**
 * The rows from the top down ([placeRows]), each in the middle of the width the circle leaves at its height; one wider
 * than its place is kept clear of the edge line. A row marked [GROUP] or [TURN] begins a group.
 */
@Composable
private fun Rows(isRound: Boolean, share: Float, content: @Composable () -> Unit) {
    Layout(content) { measurables, constraints ->
        val placeables = measurables.map { it.measure(Constraints()) }
        val margin = MARGIN.toPx()
        val right = constraints.maxWidth - DONE_WIDTH.toPx() - margin
        val radius = constraints.maxWidth / share / 2
        val middle = constraints.maxHeight / 2f
        val rows =
            measurables.zip(placeables) { measurable, row ->
                // The turn's row is narrow where it is far from the middle, at its arrow: wherever the row over it
                // fits, it does.
                val rim = right - row.width
                val isFree = !isRound || measurable.layoutId == TURN
                val reach = if (isFree) middle else sqrt((rim * (2 * radius - rim)).coerceAtLeast(0f))
                PlacedRow(row.height, startsGroup = measurable.layoutId != null, reach.coerceAtLeast(row.height / 2f))
            }
        val gaps = MIN_GAP.roundToPx()..MAX_GAP.roundToPx()
        val tops = placeRows(rows, constraints.maxHeight, gaps, INNER_GAP.roundToPx())
        layout(constraints.maxWidth, constraints.maxHeight) {
            placeables.zip(tops).forEach { (row, top) ->
                val far = maxOf(abs(top - middle), abs(top + row.height - middle))
                val rim = if (isRound) radius - sqrt((radius * radius - far * far).coerceAtLeast(0f)) else 0f
                val left = rim + margin
                val x = if (row.width > right - left) right - row.width else left + (right - left - row.width) / 2
                row.place(x.roundToInt(), top)
            }
        }
    }
}

/** A row of the panel: how far from the middle of the height, up or down, the circle leaves its width. */
internal class PlacedRow(val height: Int, val startsGroup: Boolean, val reach: Float)

/**
 * The tops of the rows in the height, with the largest gap between the groups that leaves every row within its reach,
 * as near the middle as they allow: the wide number goes to the middle rather than lose a digit at the rim. When even
 * the least gap does not, they are over their reach alike at both ends.
 */
internal fun placeRows(rows: List<PlacedRow>, height: Int, gaps: IntRange, inner: Int): List<Int> {
    val middle = height / 2f
    var tops = emptyList<Int>()
    for (gap in gaps.reversed()) {
        // From the first row's top.
        var end = 0
        val offsets =
            rows.mapIndexed { index, row ->
                if (index > 0) end += if (row.startsGroup) gap else inner
                end.also { end += row.height }
            }
        val lowest = rows.zip(offsets) { row, offset -> middle - row.reach - offset }.maxOrNull() ?: return tops
        val highest = rows.zip(offsets) { row, offset -> middle + row.reach - offset - row.height }.min()
        val fits = lowest <= highest
        val top = if (fits) ((height - end) / 2f).coerceIn(lowest, highest) else (lowest + highest) / 2
        tops = offsets.map { (top + it).roundToInt() }
        if (fits) break
    }
    return tops
}

// The heart rate, or in its place why the numbers are not of now.
@Composable
private fun TopRow(panel: SidePanel) {
    when (panel.state) {
        SidePanel.State.CURRENT ->
            panel.heartRate?.let {
                Row(
                    Modifier.layoutId(GROUP),
                    horizontalArrangement = Arrangement.spacedBy(2.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Symbol(R.drawable.ic_heart_filled, palette.heart, HEART)
                    PanelText(it.roundToInt().toString(), HEART_TEXT, palette.primaryText)
                }
            }

        SidePanel.State.POSITION_LOST -> Box(Modifier.layoutId(GROUP)) { NoPositionSign(STATE_SIGN) }

        SidePanel.State.PAUSED, SidePanel.State.AUTO_PAUSED ->
            Box(Modifier.layoutId(GROUP)) { PausedSign(panel.state == SidePanel.State.AUTO_PAUSED, STATE_SIGN) }
    }
}

// Emphasised, on its own surface: near, or just told.
@Composable
private fun TurnRow(turn: NavigationState, shown: SidePanel.Turn) {
    val surface = if (shown.isEmphasised) palette.turnSurface else Color.Transparent
    Column(
        Modifier
            .layoutId(TURN)
            .background(surface, RoundedCornerShape(TURN_CORNER))
            .padding(horizontal = 4.dp, vertical = 2.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(TURN_GAP),
    ) {
        // The arrows leave a margin in their icon: it is not the row's.
        Box(Modifier.size(TURN_WIDTH, TURN_HEIGHT), contentAlignment = Alignment.Center) {
            Icon(
                painterResource(turn.turn.icon),
                contentDescription = null,
                tint = palette.turnArrow,
                modifier = Modifier.requiredSize(TURN_ICON),
            )
            if (turn.roundaboutExit > 0) {
                Box(Modifier.align(Alignment.BottomEnd).offset(x = 2.dp)) {
                    PanelText(turn.roundaboutExit.toString(), EXIT_TEXT, palette.primaryText)
                }
            }
        }
        PanelText(PlaceTexts.distance(shown.meters), TURN_TEXT, palette.primaryText)
    }
}

// The largest text of the screen, its unit small under it; to the route's start in the color of the way there.
@Composable
private fun MainRows(state: AppState, panel: SidePanel, modifier: Modifier) {
    val (number, unit) = splitUnit(fieldText(state, panel.main))
    val isToStart = panel.isToStart && panel.main.metric == Metric.REMAINING_DISTANCE
    val color = if (isToStart) palette.approach else palette.primaryText
    // Mixed with the panel, not let through: a transparent outline would show over the digits.
    val dimmed = color.copy(alpha = DIMMED_ALPHA).compositeOver(palette.panel)
    MainNumber(number, if (panel.isMainDimmed) dimmed else color, modifier.layoutId(GROUP))
    if (unit.isNotEmpty()) PanelText(unit, UNIT_TEXT, palette.secondaryText, modifier)
}

@Composable
private fun MainNumber(text: String, color: Color, modifier: Modifier) {
    // One size for every number, the largest that holds three digits where the circle is narrower: it does not change
    // as they do, and the numbers have no more digits (WorkoutTexts.speed, platform::Distance).
    val measurer = rememberTextMeasurer()
    val density = LocalDensity.current
    val panelWidth = LocalConfiguration.current.screenWidthDp.dp
    val size =
        remember(density, panelWidth) {
            val room = with(density) { (panelWidth * MAIN_WIDTH_SHARE).toPx() }
            MEASURED_TEXT * (room / measurer.measure("000", panelStyle(MEASURED_TEXT)).size.width)
        }
    PanelText(text, size, color, modifier)
}

// The second number, warm, under its symbol.
@Composable
private fun AccentRows(state: AppState, field: SidePanel.Field, isToStart: Boolean, modifier: Modifier) {
    val isLeftToStart = isToStart && field.metric == Metric.REMAINING_DISTANCE
    val color = if (isLeftToStart) palette.approach else palette.accent
    val icon =
        when (field.metric) {
            Metric.ASCENT, Metric.REMAINING_ASCENT -> R.drawable.ic_climb
            Metric.ARRIVAL -> R.drawable.ic_operating_hours
            Metric.REMAINING_DISTANCE -> if (isLeftToStart) R.drawable.ic_route_start else R.drawable.ic_route_finish
            else -> R.drawable.ic_track
        }
    Symbol(icon, color, ACCENT_ICON, modifier.layoutId(GROUP))
    PanelText(fieldText(state, field), ACCENT_TEXT, color, modifier)
}

@Composable
private fun Symbol(icon: Int, color: Color, size: Dp, modifier: Modifier = Modifier) =
    Icon(painterResource(icon), contentDescription = null, tint = color, modifier = modifier.size(size))

/**
 * A line of the panel, heavy and round: the watch's font has no rounded face, so its outline is drawn with round joins.
 * As high as its capitals, so that the rows' gaps are what is seen between them.
 */
@Composable
private fun PanelText(text: String, size: TextUnit, color: Color, modifier: Modifier = Modifier) {
    val measurer: TextMeasurer = rememberTextMeasurer()
    val density = LocalDensity.current
    val layout = remember(text, size, density) { measurer.measure(text, panelStyle(size), maxLines = 1) }
    val (width, height) =
        with(density) { layout.size.width.toDp() to ceil(size.toPx() * CAPITALS_SHARE + size.toPx() * OUTLINE).toDp() }
    Spacer(
        modifier
            .size(width, height)
            .semantics { this.text = AnnotatedString(text) }
            .drawBehind {
                val outline = size.toPx() * OUTLINE
                val at = Offset(0f, this.size.height - outline / 2 - layout.firstBaseline)
                val stroke = Stroke(outline, join = StrokeJoin.Round, cap = StrokeCap.Round)
                // The style told in both: a layout keeps the last one drawn with.
                drawText(layout, color, at, drawStyle = Fill)
                drawText(layout, color, at, drawStyle = stroke)
            },
    )
}

private fun panelStyle(size: TextUnit) =
    TextStyle(fontSize = size, fontWeight = FontWeight.Bold, letterSpacing = size * OUTLINE / 2)

/** As the pages show the metric, from the value the core gave; a dash when it is not known. */
@Composable
private fun fieldText(state: AppState, field: SidePanel.Field): String {
    val value = field.value ?: return WorkoutTexts.NOTHING
    val context = LocalContext.current
    return when (field.metric) {
        Metric.CURRENT_SPEED -> WorkoutTexts.speed(context, value, state.settings.imperialUnits, isShort = true)

        Metric.ASCENT, Metric.REMAINING_ASCENT -> PlaceTexts.altitudeValue(value)

        Metric.ARRIVAL -> {
            val now = rememberSecond()
            val arrival = now + (value * MS_PER_S).toLong()
            DateFormat.getTimeFormat(context).format(Date(arrival)) + arrivalDayMark(now, arrival)
        }

        else -> PlaceTexts.distance(value)
    }
}

/** "7.8 km" as its number and its unit, whichever space is between them; without one, the text whole. */
internal fun splitUnit(text: String): Pair<String, String> {
    val space = text.indexOfLast { it.isWhitespace() || it == NARROW_SPACE }
    return if (space < 0) text to "" else text.substring(0, space) to text.substring(space + 1)
}

private const val GROUP = "group"
private const val TURN = "turn"
private const val DPI_PER_DP = 160f
private const val MS_PER_S = 1000.0
private const val NARROW_SPACE = '\u202F'

private val EDGE_WIDTH = 2.dp
private val DONE_WIDTH = 4.dp
private val MARGIN = 2.dp
private val INNER_GAP = 4.dp
private val MIN_GAP = 4.dp
private val MAX_GAP = 12.dp

private val HEART = 9.dp
private val HEART_TEXT = 11.sp
private val STATE_SIGN = 14.dp
private val TURN_WIDTH = 34.dp
private val TURN_HEIGHT = 27.dp
private val TURN_ICON = 42.dp
private val TURN_CORNER = 8.dp
private val TURN_GAP = 3.dp
private val TURN_TEXT = 15.sp
private val EXIT_TEXT = 11.sp
private val UNIT_TEXT = 11.sp
private val ACCENT_ICON = 13.dp
private val ACCENT_TEXT = 14.sp

// Of three digits of the large number, in the screen's width.
private val MEASURED_TEXT = 100.sp
private const val MAIN_WIDTH_SHARE = 0.275f

// Of the font's size: its capitals and digits, and the outline that rounds them.
private const val CAPITALS_SHARE = 0.711f
private const val OUTLINE = 0.07f
private const val DIMMED_ALPHA = 0.45f
