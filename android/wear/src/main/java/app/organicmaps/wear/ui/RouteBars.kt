package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.sizeIn
import androidx.compose.foundation.layout.wrapContentSize
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import kotlin.math.roundToInt

/**
 * While the route is built, as PlanningPanel in the watchOS app: what is calculated, to where, and Cancel; the map
 * stays seen around it.
 */
@Composable
internal fun PlanningPanel(navigator: Navigator, modifier: Modifier = Modifier) =
    WaitPanel(R.string.watch_route_calculating, navigator.destination?.name, navigator::cancel, modifier)

/** Go waits for a recent position (review 9 P1-5): said over the planned route's map, with Cancel, as on watchOS. */
@Composable
internal fun PositionWaitPanel(navigator: Navigator, modifier: Modifier = Modifier) =
    WaitPanel(R.string.watch_waiting_for_gps, name = null, navigator::cancelWaitingForPosition, modifier.overMap())

@Composable
private fun WaitPanel(text: Int, name: String?, onCancel: () -> Unit, modifier: Modifier) {
    Column(
        modifier =
            modifier
                .background(palette.panel.copy(alpha = PANEL_ALPHA), RoundedCornerShape(PANEL_CORNER))
                .keepTouches()
                .padding(start = 12.dp, end = 12.dp, top = 8.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Waiting(Modifier.size(PROGRESS))
        Marquee(stringResource(text), style = MaterialTheme.typography.labelSmall)
        name?.takeIf { it.isNotEmpty() }?.let {
            Text(
                it,
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.marquee(),
            )
        }
        Text(
            stringResource(R.string.cancel),
            style = MaterialTheme.typography.labelSmall,
            color = palette.danger,
            textAlign = TextAlign.Center,
            modifier =
                Modifier
                    .clickable(role = Role.Button, onClick = onCancel)
                    .sizeIn(minWidth = touchTarget(), minHeight = touchTarget())
                    .wrapContentSize(),
        )
    }
}

/**
 * The planned route over the map, as RoutePreview in the watchOS app, along the round screen's rim: its length and
 * climb with its time at the very bottom, opening its overview; the cross that cancels it and the green
 * start of the navigation on the sides, as far from the rim as the buttons at the top.
 */
@Composable
internal fun BoxScope.RoutePreviewBar(navigator: Navigator, screen: Dp, onOverview: () -> Unit) {
    val route = navigator.route ?: return
    val context = LocalContext.current
    val minutes = (route.timeSeconds / SECONDS_PER_MINUTE).roundToInt()
    // The ruler only measures.
    val time = if (navigator.type == RouteType.RULER) null else PlaceTexts.interval(context, minutes)
    BottomLens(screen, onOverview, time) {
        LensDistance(route.distanceMeters, route.elevation?.ascent)
    }
    RimButtons(
        screen,
        close = RimClose(R.string.cancel, navigator::cancel),
        startIcon = navigator.type.icon.takeIf { navigator.canStart },
        onStart = navigator::start,
    )
}

/** The cross of what is over the map, told by what it does. */
internal class RimClose(val label: Int = R.string.close, val onClick: () -> Unit)

/**
 * The cross and, with an icon, the green start at the ends of the lens along the rim, or over the strip of a square
 * screen ([BottomPlaces]); beside a panel at the left the cross is at the bottom, clear of it.
 */
@Composable
internal fun BoxScope.RimButtons(
    screen: Dp,
    close: RimClose,
    startIcon: Int?,
    onStart: () -> Unit,
    isBesidePanel: Boolean = false,
) {
    val radius = screen / 2 - RIM_BUTTON / 2 - RIM_GAP
    val start = rememberBottomPlaces(screen).start
    RoundButton(
        R.drawable.ic_close,
        close.label,
        Modifier.align(Alignment.Center).let {
            if (isBesidePanel) it.offset(-radius * CLOSE_SIN, radius * CLOSE_COS) else it.offset(-start.x, start.y)
        },
        close.onClick,
    )
    if (startIcon != null) {
        val main = rememberMainAction(R.string.p2p_start, onStart)
        RoundButton(
            startIcon,
            R.string.p2p_start,
            Modifier.align(Alignment.Center).offset(start.x, start.y).then(main.modifier),
            onStart,
            RoundLook(main),
        )
    }
}

@Composable
internal fun RoundButton(
    icon: Int,
    description: Int,
    modifier: Modifier,
    onClick: () -> Unit,
    look: RoundLook = RoundLook(),
) {
    val main = look.main
    val color = if (look.isGreen) palette.goodSurface else palette.panel.copy(alpha = PANEL_ALPHA)
    Box(
        modifier =
            modifier
                .size(touchTarget())
                .clickable(role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Box(Modifier.size(RIM_BUTTON).overMap().background(color, CircleShape), Alignment.Center) {
            val face =
                @Composable {
                    Icon(
                        painterResource(icon),
                        contentDescription = stringResource(description),
                        tint = look.tint ?: palette.primaryText,
                        modifier = Modifier.size(ICON),
                    )
                }
            if (main == null) face() else main.Hint(face)
        }
    }
}

/** With the main action a start, green; the place's buttons are alike, their icons colored. */
internal class RoundLook(val main: MainAction? = null, val isGreen: Boolean = main != null, val tint: Color? = null)

private const val PANEL_ALPHA = 0.8f
private const val SECONDS_PER_MINUTE = 60.0
private val PANEL_CORNER = 18.dp
private val PROGRESS = 24.dp
internal val RIM_BUTTON = 42.dp
private val ICON = 22.dp
internal val RIM_GAP = 4.dp

// Beside the panel, 8 degrees left of the bottom.
private const val CLOSE_SIN = 0.139f
private const val CLOSE_COS = 0.990f

// The watchOS red of a cancel.
