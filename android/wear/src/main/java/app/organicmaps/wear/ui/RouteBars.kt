package app.organicmaps.wear.ui

import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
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
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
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
import androidx.wear.compose.foundation.LocalReduceMotion
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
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

/** Null without a route planned; the last opened, a place, a point chosen or a trail, is over its card. */
internal val AppState.routeStep: RouteStep?
    get() {
        val isCovered = model.picking.isActive || showsPlaceCard ||
            (trails.preview != null && navigator.phase == Navigator.Phase.IDLE)
        // Without the location access or with the location off no position will come: only a start on the map helps.
        return if (isCovered) null else navigator.step(canLocate = locationLack == null)
    }

internal fun Navigator.step(canLocate: Boolean) = routeStep(phase, wantedPoint, isWaitingForPosition, canLocate)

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

internal fun Navigator.goBack(step: RouteStep) = when (step) {
    RouteStep.Starting -> cancelWaitingForPosition()
    is RouteStep.Ask, RouteStep.Locating -> stopAsking()
    RouteStep.Building, RouteStep.Ready -> cancel()
}

/** "↗ 46 m", null without a climb. */
private fun climbText(ascent: Double?): String? = ascent?.takeIf { it > 0 }?.let { "↗ " + PlaceTexts.altitudeValue(it) }

/**
 * The card of a step of the way to go, over the map without one too: it comes and goes, the lens rising and falling, at
 * once where another card takes its place. Its words open the route's overview once it is built.
 */
@Composable
internal fun BoxScope.RouteCard(state: AppState, places: MapCardPlaces, links: MapLinks) {
    val navigator = state.navigator
    val step = state.routeStep
    val last = remember { LastCard() }
    if (step != null) {
        last.content = cardContent(navigator, step)
        last.places = places
    }
    // Beside a panel the button is not over the lens, for a moment only; the panel of a way begun comes at once.
    val hasPanel = (places.besidePanel ?: last.places?.besidePanel) != null
    val isAtOnce = LocalReduceMotion.current || state.hasOverMap || hasPanel
    val progress =
        animateFloatAsState(
            if (step != null) 1f else 0f,
            if (isAtOnce) snap() else tween(OPEN_MS, easing = FastOutSlowInEasing),
            label = "card",
        )
    if (step == null && (isAtOnce || progress.value == 0f)) return
    // Leaving, it holds no place on the map any more.
    CompositionLocalProvider(LocalMapControls provides LocalMapControls.current.takeIf { step != null }) {
        MapCard(
            last.content ?: return@CompositionLocalProvider,
            last.places ?: return@CompositionLocalProvider,
            CardGrowth { if (isAtOnce) 1f else progress.value },
            onOpen = links.route.takeIf { step.isBuilt },
            onMain = { step.act(navigator, links) },
        )
    }
}

private val RouteStep?.isBuilt: Boolean get() = this == RouteStep.Ready || this == RouteStep.Starting

private fun RouteStep?.act(navigator: Navigator, links: MapLinks) = when (this) {
    RouteStep.Ready -> navigator.start()
    is RouteStep.Ask -> links.search()
    else -> Unit
}

/** On the screen while it goes. */
private class LastCard {
    var content: MapCardContent? = null
    var places: MapCardPlaces? = null
}

@Composable
private fun cardContent(navigator: Navigator, step: RouteStep): MapCardContent {
    val waiting = stringResource(R.string.watch_gps_wait)
    val waitingSpoken = stringResource(R.string.watch_waiting_for_gps)
    val length = navigator.route?.let { PlaceTexts.distance(it.distanceMeters) }.orEmpty()
    return when (step) {
        is RouteStep.Ask -> {
            val isStart = step.kind == Navigator.PointKind.START
            MapCardContent(
                stringResource(if (isStart) R.string.choose_start_location else R.string.choose_destination),
                below = stringResource(R.string.watch_tap_map),
                main = MapCardContent.Main.GoOn(R.drawable.ic_search, R.string.search),
            )
        }

        RouteStep.Locating -> MapCardContent(waiting, waitingSpoken, main = MapCardContent.Main.Wait)

        RouteStep.Building ->
            MapCardContent(
                stringResource(R.string.watch_route_building),
                stringResource(R.string.watch_route_calculating),
                below = navigator.destination?.name?.takeIf { it.isNotEmpty() },
                main = MapCardContent.Main.Wait,
            )

        RouteStep.Starting ->
            MapCardContent(waiting, waitingSpoken, below = length, main = MapCardContent.Main.Wait)

        RouteStep.Ready -> {
            val minutes = ((navigator.route?.timeSeconds ?: 0.0) / SECONDS_PER_MINUTE).roundToInt()
            // The ruler only measures: neither a time nor a start.
            val isRuler = navigator.type == RouteType.RULER
            MapCardContent(
                length,
                isNumber = true,
                below =
                    if (isRuler) {
                        null
                    } else {
                        listOfNotNull(
                            climbText(navigator.route?.elevation?.ascent),
                            PlaceTexts.interval(LocalContext.current, minutes),
                        ).joinToString(SEPARATOR)
                    },
                main = if (navigator.canStart) MapCardContent.Main.Start(navigator.type.icon) else null,
            )
        }
    }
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
            RoundLook(main, RoundLook.Fill.GOOD),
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
    val color =
        when (look.fill) {
            RoundLook.Fill.PANEL -> palette.panel.copy(alpha = PANEL_ALPHA)
            RoundLook.Fill.ACTION -> palette.action
            RoundLook.Fill.GOOD -> palette.goodSurface
        }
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
                        tint = palette.primaryText,
                        modifier = Modifier.size(ICON),
                    )
                }
            if (main == null) face() else main.Hint(face)
        }
    }
}

/** Blue goes on, green starts. */
internal class RoundLook(val main: MainAction? = null, val fill: Fill = Fill.PANEL) {
    enum class Fill { PANEL, ACTION, GOOD }
}

internal const val PANEL_ALPHA = 0.8f
private const val SECONDS_PER_MINUTE = 60.0
internal val RIM_BUTTON = 42.dp
private val ICON = 22.dp
internal val RIM_GAP = 4.dp

// Beside the panel, 8 degrees left of the bottom.
private const val CLOSE_SIN = 0.139f
private const val CLOSE_COS = 0.990f

// The watchOS red of a cancel.
