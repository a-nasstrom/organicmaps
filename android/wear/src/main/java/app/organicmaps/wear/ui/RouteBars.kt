package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Loop
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteEnd
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.askedName
import app.organicmaps.wear.route.isBuilding
import app.organicmaps.wear.route.loop
import app.organicmaps.wear.route.stopAsking
import app.organicmaps.wear.route.wantedEnd
import app.organicmaps.wear.route.wantedPoint
import kotlin.math.roundToInt

/**
 * The way to go, each step told by the one card at the bottom of the map, as RouteStep in the watchOS app; the cross
 * and the swipe back take one step back.
 */
internal sealed interface RouteStep {
    /**
     * An end of the route is asked for, while the other is chosen or while points are added after the finish: it is
     * chosen on the map or found by the search.
     */
    data class Ask(val kind: Navigator.PointKind) : RouteStep

    /** The finish is chosen: its route starts at the user, once the position is known. */
    data object Locating : RouteStep

    data object Building : RouteStep

    data object Ready : RouteStep

    /** Go waits for a recent position. */
    data object Starting : RouteStep
}

internal fun Navigator.step(canLocate: Boolean): RouteStep? {
    if (isBuilding) return RouteStep.Building
    // An end opened to be changed is chosen, not waited for.
    return routeStep(phase, wantedPoint, isWaitingForPosition, canLocate && wantedEnd == null)
}

internal fun routeStep(
    phase: Navigator.Phase,
    wanted: Navigator.PointKind?,
    isWaitingAfterGo: Boolean,
    canLocate: Boolean,
): RouteStep? = when {
    phase == Navigator.Phase.BUILDING -> RouteStep.Building
    phase == Navigator.Phase.PREVIEW && isWaitingAfterGo -> RouteStep.Starting
    wanted == Navigator.PointKind.START && canLocate -> RouteStep.Locating
    wanted != null -> RouteStep.Ask(wanted)
    phase == Navigator.Phase.PREVIEW -> RouteStep.Ready
    else -> null
}

/** Returns the round trip dropped, if it was one: the way back is to the others found with it. */
internal fun Navigator.goBack(step: RouteStep): Loop? {
    val loop = loop
    when (step) {
        RouteStep.Starting -> cancelWaitingForPosition()
        is RouteStep.Ask, RouteStep.Locating -> stopAsking()
        RouteStep.Building -> cancelBuilding()
        RouteStep.Ready -> cancel()
    }
    return loop.takeIf { phase == Navigator.Phase.IDLE }
}

/** What the card tells of the [step], called so among the cards. */
@Composable
internal fun Navigator.cardContent(step: RouteStep, id: Any): MapCardContent {
    val waiting =
        MapCardContent.Line(stringResource(R.string.watch_gps_wait), stringResource(R.string.watch_waiting_for_gps))
    val length = MapCardContent.Line(route?.let { PlaceTexts.distance(it.distanceMeters) }.orEmpty())
    return when (step) {
        is RouteStep.Ask -> {
            val isStart = step.kind == Navigator.PointKind.START
            val end =
                when {
                    wantedEnd == RouteEnd.LOOP_TOWARDS -> R.string.watch_loop_towards
                    isStart -> R.string.choose_start_location
                    else -> R.string.choose_destination
                }
            MapCardContent(
                id,
                MapCardContent.Line(stringResource(end)),
                below = MapCardContent.Line(stringResource(R.string.watch_tap_map)),
                main = MapCardContent.Main.GoOn(R.drawable.ic_search, R.string.search),
            )
        }

        RouteStep.Locating -> MapCardContent(id, waiting, main = MapCardContent.Main.Wait)

        RouteStep.Building ->
            MapCardContent(
                id,
                MapCardContent.Line(
                    stringResource(R.string.watch_route_building),
                    stringResource(R.string.watch_route_calculating),
                ),
                below = askedName.takeIf { it.isNotEmpty() }?.let { MapCardContent.Line(it) },
                main = MapCardContent.Main.Wait,
            )

        RouteStep.Starting -> MapCardContent(id, waiting, below = length, main = MapCardContent.Main.Wait)

        RouteStep.Ready ->
            MapCardContent(
                id,
                length,
                isNumber = true,
                // The ruler only measures: neither a time nor a start.
                below = if (type == RouteType.RULER) null else MapCardContent.Line(otherWaysTold() ?: climbAndTime()),
                main = if (canStart) MapCardContent.Main.Start(type.icon) else null,
            )
    }
}

@Composable
private fun Navigator.otherWaysTold(): String? = when {
    otherWays.isSearching -> stringResource(R.string.watch_other_ways_search)
    otherWays.tellsNone -> stringResource(R.string.watch_other_ways_none)
    else -> null
}

@Composable
private fun Navigator.climbAndTime(): String {
    val climb = route?.elevation?.ascent?.takeIf { it > 0 }?.let(::climbText)
    val time = PlaceTexts.interval(LocalContext.current, minutesOf(route?.timeSeconds ?: 0.0))
    return listOfNotNull(climb, time).joinToString(SEPARATOR)
}

/** "↗ 46 m", the sign drawn as ours in the card (ClimbMarquee). */
internal fun climbText(ascent: Double): String = "↗ " + PlaceTexts.altitudeValue(ascent)

internal fun minutesOf(seconds: Double): Int = (seconds / SECONDS_PER_MINUTE).roundToInt()

@Composable
internal fun RoundButton(
    icon: Int,
    description: Int,
    modifier: Modifier,
    onClick: () -> Unit,
    look: RoundLook = RoundLook(),
) {
    val main = look.main
    val color =
        when (look.fill) {
            RoundLook.Fill.PANEL -> palette.panel.copy(alpha = PANEL_ALPHA)
            RoundLook.Fill.ACTION -> palette.action
            RoundLook.Fill.GOOD -> palette.goodSurface
            RoundLook.Fill.DANGER -> palette.dangerSurface
        }
    Box(
        modifier =
            modifier
                .size(touchTarget())
                .clickable(look.isEnabled, role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        val shade = if (look.isEnabled) Modifier else Modifier.alpha(DISABLED_ALPHA)
        Box(Modifier.size(RIM_BUTTON).overMap().then(shade).background(color, CircleShape), Alignment.Center) {
            val face =
                @Composable {
                    Icon(
                        painterResource(icon),
                        contentDescription = stringResource(description),
                        tint = palette.primaryText,
                        modifier = Modifier.size(ICON),
                    )
                }
            if (main == null) face() else main.Hint(face)
        }
    }
}

/** Blue goes on, green starts, red removes. */
internal class RoundLook(
    val main: MainAction? = null,
    val fill: Fill = Fill.PANEL,
    val isEnabled: Boolean = true,
    val sign: CircleSign? = null,
) {
    enum class Fill { PANEL, ACTION, GOOD, DANGER }
}

/** The sign of a circle that tells a [choice]: blue when it is chosen, gray while it is any. */
internal class CircleSign(val choice: String, val isChosen: Boolean, val degrees: Float)

internal const val PANEL_ALPHA = 0.8f
private const val DISABLED_ALPHA = 0.4f
private const val SECONDS_PER_MINUTE = 60.0
internal val RIM_BUTTON = 42.dp
private val ICON = 22.dp
internal val RIM_GAP = 4.dp

// The watchOS red of a cancel.
