package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Guide
import app.organicmaps.wear.route.NavigationState
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Turn

/**
 * What to do now, in one thin row under the clock, as the top of the watchOS app's map while navigating: the route
 * being built again, its start, a stop or the sunset told for a few seconds, the wrong way, the way back to the
 * route, else the next turn.
 */
@Composable
internal fun GuidancePanel(state: AppState, modifier: Modifier = Modifier) {
    val navigator = state.navigator
    val guide = navigator.guide
    val now = guide.state
    val passing = guide.passing
    when {
        guide.isRerouting -> StatusPanel(stringResource(R.string.watch_rerouting), null, ORANGE, modifier)

        passing == Guide.Passing.ROUTE_START ->
            StatusPanel(stringResource(R.string.watch_route_start), R.drawable.ic_route_start, GOOD_GREEN, modifier)

        passing == Guide.Passing.STOP_REACHED ->
            StatusPanel(stringResource(R.string.watch_stop_reached), R.drawable.ic_check, GOOD_GREEN, modifier)

        now == null -> Unit

        now.isWrongWay ->
            StatusPanel(stringResource(R.string.watch_turn_around), R.drawable.ic_turn_u_left, ORANGE, modifier)

        // The next turn is not the one to take: an arrow to the point of the route ahead to rejoin it at, turning
        // as the compass's north does.
        now.isOffRoute -> {
            val text = stringResource(R.string.watch_off_route) + SEPARATOR + PlaceTexts.distance(now.rejoinMeters)
            val hasCourse = now.rejoinCourse >= 0
            StatusPanel(
                text,
                if (hasCourse) R.drawable.ic_way_arrow else R.drawable.ic_error,
                RED,
                modifier,
                rotation = if (hasCourse) now.rejoinCourse.toFloat() + state.north else 0f,
            )
        }

        // Never over a turn that is close.
        passing == Guide.Passing.DAYLIGHT && now.metersToTurn > CLOSE_TURN_M ->
            navigator.daylight?.let {
                StatusPanel(
                    daylightText(LocalContext.current, it),
                    R.drawable.ic_operating_hours,
                    if (it.isDark) RED else ORANGE,
                    modifier,
                )
            }

        now.onRoute -> TurnPanel(now, modifier)
    }
}

/** The turn, its distance, the street running in the rest of the line, the turn after it small at the end. */
@Composable
private fun TurnPanel(now: NavigationState, modifier: Modifier) {
    PanelRow(TURN_GREEN, modifier) {
        Box {
            Icon(painterResource(now.turn.icon), contentDescription = null, modifier = Modifier.size(TURN_ICON))
            if (now.roundaboutExit > 0) {
                Text(
                    now.roundaboutExit.toString(),
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier.align(Alignment.BottomEnd).offset(x = 4.dp, y = 4.dp),
                )
            }
        }
        Text(
            PlaceTexts.distance(now.metersToTurn),
            style = MaterialTheme.typography.titleMedium,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
        )
        Text(
            now.nextStreet,
            style = MaterialTheme.typography.bodySmall,
            maxLines = 1,
            modifier = Modifier.weight(1f).basicMarquee(),
        )
        if (now.thenTurn != Turn.NONE) {
            Icon(painterResource(now.thenTurn.icon), contentDescription = null, modifier = Modifier.size(THEN_ICON))
        }
    }
}

// A state of the navigation instead of the next turn; a spinner without an icon.
@Composable
private fun StatusPanel(text: String, icon: Int?, color: Color, modifier: Modifier, rotation: Float = 0f) {
    PanelRow(color, modifier) {
        if (icon == null) {
            CircularProgressIndicator(modifier = Modifier.size(STATUS_ICON), strokeWidth = 2.dp)
        } else {
            Icon(
                painterResource(icon),
                contentDescription = null,
                modifier = Modifier.size(STATUS_ICON).rotate(rotation),
            )
        }
        Text(
            text,
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
            modifier = Modifier.weight(1f).basicMarquee(),
        )
    }
}

@Composable
private fun PanelRow(color: Color, modifier: Modifier, content: @Composable RowScope.() -> Unit) {
    Row(
        modifier =
            modifier
                .height(PANEL_HEIGHT)
                .background(color, RoundedCornerShape(PANEL_HEIGHT / 2))
                .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        content = content,
    )
}

/**
 * What is left at the very bottom of the map, as RemainingView in the watchOS app, made for the round screen: a lens
 * along its edge, clear of the position over it, with the distance and the climbing left (to the route's start on the
 * approach) and the way done as an arc along the rim. A tap opens the rest and the controls.
 */
@Composable
internal fun RemainingBar(navigator: Navigator, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val now = navigator.guide.state ?: return
    val ascent = navigator.route?.elevation?.takeIf { !now.isOnApproach }?.ascentLeft(now.metersLeft)
    BottomLens(
        onOpen,
        modifier.drawWithContent {
            drawContent()
            drawProgress(now.completion.toFloat().coerceIn(0f, 1f))
        },
    ) {
        if (now.isOnApproach) {
            Text(
                stringResource(R.string.watch_to_start),
                style = MaterialTheme.typography.bodyExtraSmall,
                color = GREEN,
                maxLines = 1,
                modifier = Modifier.weight(1f, fill = false).basicMarquee(),
            )
        }
        LensDistance(now.metersLeft, ascent)
    }
}

// The way done along the rim, from the left to the right.
private fun DrawScope.drawProgress(share: Float) {
    val inset = ARC_INSET.toPx()
    val side = size.width - inset * 2
    val topLeft = Offset(inset, size.height - size.width + inset)
    val stroke = Stroke(ARC_WIDTH.toPx(), cap = StrokeCap.Round)
    val start = BOTTOM_ANGLE + ARC_SWEEP / 2
    drawArc(TRACK, start, -ARC_SWEEP, false, topLeft, Size(side, side), style = stroke)
    if (share > 0) drawArc(GREEN, start, -ARC_SWEEP * share, false, topLeft, Size(side, side), style = stroke)
}

private const val CLOSE_TURN_M = 150.0
private val PANEL_HEIGHT = 32.dp
private val TURN_ICON = 22.dp
private val THEN_ICON = 16.dp
private val STATUS_ICON = 18.dp

private const val BOTTOM_ANGLE = 90f
private const val ARC_SWEEP = 80f
private val ARC_INSET = 6.dp
private val ARC_WIDTH = 4.dp
private val TRACK = Color.White.copy(alpha = 0.25f)

// Color.navigationPanel in the watchOS app and its system colors.
private val TURN_GREEN = Color(0xFF1F733D)
private val GREEN = Color(0xFF30D158)
private val GOOD_GREEN = Color(0xFF248A3D)
private val ORANGE = Color(0xFFD97800)
private val RED = Color(0xFFD6332B)
