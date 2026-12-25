package app.organicmaps.wear.ui

import android.view.HapticFeedbackConstants
import android.view.ViewConfiguration
import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.rotary.onRotaryScrollEvent
import androidx.compose.ui.layout.boundsInRoot
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.MapSurfaceView
import app.organicmaps.wear.map.MapTouches
import app.organicmaps.wear.map.MissingMap
import app.organicmaps.wear.route.Navigator
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.roundToInt
import kotlinx.coroutines.delay

/**
 * The map with its buttons, as the watchOS app's MapScreen: the menu at the top left (during an outing the panel in its
 * place opens the outing's cards, as a swipe up from the bottom does), the position at the top right, the +/- buttons
 * on the right when the setting asks for them (placed among the other controls), a shade under the clock. The crown or
 * the bezel zooms with a tick at every half level; a double tap toggles two zooms.
 */
@Composable
internal fun MapScreen(state: AppState, isOnTop: Boolean, links: MapLinks) {
    val view = LocalView.current
    val scrollFactor = ViewConfiguration.get(LocalContext.current).scaledVerticalScrollFactor
    val focus = remember { FocusRequester() }
    BoxWithConstraints(
        modifier =
            Modifier
                .fillMaxSize()
                .onRotaryScrollEvent { event ->
                    // Clockwise zooms in, as the Digital Crown does; a quarter level per step of the crown.
                    val before = state.model.zoom
                    state.model.zoomBy((event.verticalScrollPixels / scrollFactor * ZOOM_PER_ROTARY_STEP).toDouble())
                    if (floor(state.model.zoom / TICK_ZOOM) != floor(before / TICK_ZOOM)) {
                        view.performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                    }
                    true
                }.focusRequester(focus)
                .focusable()
                .swipeUpFromBottom(state, links.route),
    ) {
        val directionLabel = stringResource(R.string.watch_direction)
        AndroidView(
            factory = { context -> MapSurfaceView(context, state.renderer, state.model, MapTouchHandler(state)) },
            modifier = Modifier.fillMaxSize(),
            update = {
                it.isOnTop = isOnTop
                it.contentDescription = state.direction.drawn?.let { drawn -> "$directionLabel ${drawn.distance}" }
            },
        )
        val density = LocalDensity.current.density
        val isRound = LocalConfiguration.current.isScreenRound
        val controls = remember(density, isRound) { MapControls { state.model.setControls(it, density, isRound) } }
        // The panel's part of the width also with the wrist down: the map is not moved by it.
        val panel = state.outingPanel(isRound)
        SideEffect { state.model.panelWidth = panel?.share ?: 0.0 }
        if (state.ambient == null) {
            CompositionLocalProvider(LocalMapControls provides controls, LocalNoticeSeen provides isOnTop) {
                MapButtons(state, maxWidth, maxHeight, links.menu.takeIf { panel == null })
                panel?.let { OutingPanelView(state, it, links) }
                state.longPressAt?.let { LongPressRing(it) }
                MapCards(state, panel, maxWidth, maxHeight, links)
            }
        }
    }
    // The crown's events go to the focused screen: back on top, the map takes them again (F3). The map stays composed
    // under the screens opened over it, so a first composition's request is not enough.
    LaunchedEffect(isOnTop) { if (isOnTop) focus.requestFocus() }
    // Left for a route or the summary: no point is chosen any more.
    val isLeft = state.navigator.phase == Navigator.Phase.BUILDING || state.navigator.arrival != null
    LaunchedEffect(isLeft) { if (isLeft) state.model.cancelPicking() }
    BackFromMap(state, links)
}

// Leaves the choice of a point or closes the card first; navigating, it leads to what is left and the stop, not out of
// the app.
@Composable
private fun BackFromMap(state: AppState, links: MapLinks) {
    val picking = state.model.picking
    val isNavigating = state.navigator.workout.isRunning
    val hasTrail = state.trails.preview != null || state.trails.way != null
    BackHandler(enabled = picking.isActive || state.selection != null || hasTrail || isNavigating) {
        when {
            picking.isActive -> state.model.cancelPicking()
            state.isPlaceDialOpen -> state.openPlaceDial(false)
            state.selection != null -> state.clearSelection()
            hasTrail -> state.trails.show(null)
            else -> links.route()
        }
    }
}

// The cards over the bottom of the map and the planning in its middle.
@Composable
private fun BoxScope.MapCards(state: AppState, panel: OutingPanel?, maxWidth: Dp, maxHeight: Dp, links: MapLinks) {
    // As AppModel.updateMissingMap: a map to download is offered with no route on the way.
    val missingMap = state.missingMap.takeIf { state.navigator.phase == Navigator.Phase.IDLE }
    TopPanels(state, panel?.beside, maxWidth, maxHeight)
    if (state.model.picking.isActive) {
        PickPlate(state, maxWidth * (panel?.share ?: 0.0).toFloat(), maxWidth, maxHeight * CARD_BOTTOM_SHARE)
    } else {
        BottomCards(state, missingMap, maxWidth, maxHeight, links)
    }
    // The card offers the map here; without it, where to get maps.
    if (missingMap == null) NoMapsOverlay(state, maxWidth, links.maps)
}

// One at a time: the place, the planned route, a map to download.
@Composable
private fun BoxScope.BottomCards(
    state: AppState,
    missingMap: MissingMap?,
    maxWidth: Dp,
    maxHeight: Dp,
    links: MapLinks,
) {
    val card =
        Modifier
            .align(Alignment.BottomCenter)
            .padding(bottom = maxHeight * CARD_BOTTOM_SHARE)
            .width(maxWidth * CARD_WIDTH_SHARE)
            .overMap()
    val navigator = state.navigator
    if (state.showsPlaceCard) {
        // Over the dial's main button. Kept under the open dial: without its frame the map would slide.
        PlaceCard(
            state,
            onOpen = links.place,
            modifier =
                Modifier
                    .align(Alignment.BottomCenter)
                    .padding(bottom = touchTarget() + CARD_GAP)
                    .width(maxWidth * CARD_WIDTH_SHARE)
                    .overMap()
                    .then(if (state.isPlaceDialOpen) Modifier.alpha(0f).clearAndSetSemantics {} else Modifier),
        )
        PlaceDial(state, minOf(maxWidth, maxHeight))
    } else if (state.trails.preview != null && navigator.phase == Navigator.Phase.IDLE) {
        TrailPreviewBar(state, minOf(maxWidth, maxHeight), links.shownWay)
    } else if (navigator.wantedPoint != null) {
        RoutePointHint(navigator, state.model.hasLocationAccess, onSearch = links.search, modifier = card)
    } else if (navigator.phase == Navigator.Phase.PREVIEW) {
        RoutePreviewBar(navigator, minOf(maxWidth, maxHeight), onOverview = links.route)
    } else if (navigator.workout.isRunning || navigator.phase == Navigator.Phase.NAVIGATING) {
        // An outing's numbers are in the panel: nothing at the bottom.
        Unit
    } else if (state.trails.way != null && navigator.phase == Navigator.Phase.IDLE) {
        WayPreviewBar(state, minOf(maxWidth, maxHeight), links.shownWay)
    } else if (state.showsPhoneRouteBar) {
        PhoneRouteBar(state, minOf(maxWidth, maxHeight))
    } else if (missingMap != null) {
        MissingMapCard(missingMap, state.maps, onClose = state::declineMissingMap, modifier = card)
    }
}

@Composable
private fun BoxScope.NoMapsOverlay(state: AppState, maxWidth: Dp, onMaps: () -> Unit) {
    if (state.hasMaps) return
    NoMapsHint(onMaps, Modifier.align(Alignment.Center).padding(horizontal = maxWidth * HINT_SIDE_SHARE))
}

// Over the top of the map's part one notice of the outing; the planning in its middle.
@Composable
private fun BoxScope.TopPanels(state: AppState, panel: SidePanel?, maxWidth: Dp, maxHeight: Dp) {
    val panelWidth = maxWidth * (panel?.share ?: 0.0).toFloat()
    val left = maxOf(panelWidth + NOTICE_GAP, maxWidth * NOTICE_LEFT_SHARE)
    val notice =
        Modifier
            .align(Alignment.TopStart)
            .padding(start = left, top = maxHeight * GUIDANCE_TOP_SHARE)
            .width(maxWidth * NOTICE_RIGHT_SHARE - left)
            .overMap()
    OutingNotice(state, panel, rememberRouteNotRestored(state.navigator), notice)
    val center = Modifier.align(Alignment.Center).offset(x = panelWidth / 2)
    if (state.navigator.phase == Navigator.Phase.BUILDING) {
        PlanningPanel(state.navigator, center)
    } else if (state.navigator.phase == Navigator.Phase.PREVIEW && state.navigator.isWaitingForPosition) {
        PositionWaitPanel(state.navigator, center)
    }
}

// Continue of a navigation whose route could not be read back: a recording now, told once for a while (review 7
// P1-2: an effect keyed on the flag it clears was cancelled within its delay, and the notice stayed for good).
@Composable
private fun rememberRouteNotRestored(navigator: Navigator): Boolean {
    var isTelling by remember { mutableStateOf(false) }
    LaunchedEffect(navigator) {
        tellOnce(
            isSet = { navigator.recoveredWithoutRoute },
            take = navigator::takeRecoveredWithoutRoute,
            millis = (WearMapNative.nativeOnceNoticeSeconds() * MS_PER_S).toLong(),
        ) { isTelling = it }
    }
    return isTelling
}

/**
 * Each time [isSet] turns true and [take] takes it, [show] true for [millis], then false. Clearing the flag does not
 * cut the time short: the flag is watched as a flow, not as the key of the effect.
 */
internal suspend fun tellOnce(isSet: () -> Boolean, take: () -> Boolean, millis: Long, show: (Boolean) -> Unit) {
    snapshotFlow(isSet).collect { set ->
        if (set && take()) {
            show(true)
            delay(millis)
            show(false)
        }
    }
}

/**
 * The frames of what lies over the map, as Compose lays them out, in the screen's pixels: the route's overview and a
 * selected point keep clear of them (wearable::screen::GetFreeArea). Told to [onChange] as fours of left, top, right,
 * bottom.
 */
internal class MapControls(private val onChange: (FloatArray) -> Unit) {
    private val frames = mutableMapOf<Any, Rect>()

    fun put(key: Any, frame: Rect) {
        if (frames.put(key, frame) != frame) tell()
    }

    fun remove(key: Any) {
        if (frames.remove(key) != null) tell()
    }

    private fun tell() = onChange(frames.values.flatMap { listOf(it.left, it.top, it.right, it.bottom) }.toFloatArray())
}

internal val LocalMapControls = staticCompositionLocalOf<MapControls?> { null }

/** Lies over the map: what must stay seen keeps clear of it. */
internal fun Modifier.overMap(): Modifier = composed {
    val controls = LocalMapControls.current ?: return@composed Modifier
    val key = remember { Any() }
    DisposableEffect(controls) { onDispose { controls.remove(key) } }
    Modifier.onGloballyPositioned { controls.put(key, it.boundsInRoot()) }
}

// Choosing a point, the finger moves the map from the bottom too.
private val AppState.isSwipedToCards: Boolean
    get() = navigator.workout.isRunning && ambient == null && !model.picking.isActive

/** Up from the bottom of the screen, over the map and the panel: the outing's cards; a tap there is still a tap. */
private fun Modifier.swipeUpFromBottom(state: AppState, onSwipe: () -> Unit) = composed {
    val isEnabled = state.isSwipedToCards
    val latest by rememberUpdatedState(onSwipe)
    pointerInput(isEnabled) {
        if (!isEnabled) return@pointerInput
        awaitEachGesture {
            val down = awaitFirstDown(requireUnconsumed = false, pass = PointerEventPass.Initial)
            if (down.position.y < size.height * (1 - SWIPE_EDGE_SHARE)) return@awaitEachGesture
            var isOurs = false
            var isDone = false
            while (true) {
                val change = awaitPointerEvent(PointerEventPass.Initial).changes.firstOrNull { it.id == down.id }
                if (change == null || !change.pressed) break
                val moved = change.position - down.position
                // Before the map takes it for a drag of its own.
                if (!isOurs) isOurs = -moved.y > viewConfiguration.touchSlop / 2 && -moved.y > abs(moved.x)
                if (isOurs) change.consume()
                if (isOurs && !isDone && -moved.y > size.height * SWIPE_SHARE) {
                    isDone = true
                    latest()
                }
            }
        }
    }
}

private class MapTouchHandler(private val state: AppState) : MapTouches {
    override val mayOpenCard: Boolean get() = state.mayMapTapOpenCard

    override fun onTap(x: Float, y: Float) {
        if (!state.model.picking.isActive) return state.dropPin(x, y)
        // Under the mark.
        state.model.coordinateAt(x, y)?.let { (lat, lon) -> state.model.slideTo(lat, lon) }
    }

    override fun onLongPressRing(x: Float, y: Float, shown: Boolean) {
        state.longPressAt = if (shown) Offset(x, y) else null
    }

    override fun onLongPress(x: Float, y: Float) = state.selectNearest(x, y)

    override fun onDoubleTap(x: Float, y: Float) = state.doubleTap(x, y)

    override val isLongTapped: Boolean get() = state.selection?.isLongTapped == true

    override fun onDragFromLongTapped() = state.startPicking()
}

// The long tap's progress around the finger, in green, as LongPressRing in MapScreen.swift.
@Composable
private fun LongPressRing(at: Offset) {
    val progress = remember(at) { Animatable(0f) }
    LaunchedEffect(at) {
        val millis = (MapSurfaceView.LONG_PRESS_MS - MapSurfaceView.RING_DELAY_MS).toInt()
        progress.animateTo(1f, tween(millis, easing = LinearEasing))
    }
    val size = with(LocalDensity.current) { RING_SIZE.toPx() }
    val trackColor = palette.panel.copy(alpha = RING_TRACK_ALPHA)
    val color = palette.good
    Canvas(
        Modifier
            .offset { IntOffset((at.x - size / 2).roundToInt(), (at.y - size / 2).roundToInt()) }
            .size(RING_SIZE),
    ) {
        val width = RING_WIDTH.toPx()
        val inset = width / 2
        val arcSize = Size(this.size.width - width, this.size.height - width)
        drawArc(
            trackColor,
            0f,
            FULL_TURN,
            false,
            Offset(inset, inset),
            arcSize,
            style = Stroke(width),
        )
        drawArc(
            color,
            -QUARTER_TURN,
            FULL_TURN * progress.value,
            false,
            Offset(inset, inset),
            arcSize,
            style = Stroke(width, cap = StrokeCap.Round),
        )
    }
}

// The shade under the clock and the buttons over the map, not drawn with the wrist down.
@Composable
private fun BoxScope.MapButtons(state: AppState, width: Dp, height: Dp, onMenu: (() -> Unit)?) {
    // A shade under the clock and the buttons, as the watch's own map apps have: the time reads over a light map.
    Box(
        Modifier
            .fillMaxWidth()
            .height(SHADE_HEIGHT)
            .background(
                Brush.verticalGradient(
                    listOf(
                        palette.panel.copy(alpha = if (state.isDarkMap) DARK_SHADE else LIGHT_SHADE),
                        Color.Transparent,
                    ),
                ),
            ),
    )
    // The dial's own buttons reach there.
    if (state.isPlaceDialOpen) return
    // The buttons' centers at 45 degrees inside the round screen, their small circles clear of the rim.
    val diagonal = (minOf(width, height) / 2 - BUTTON_CIRCLE / 2 - RIM) * COS_45
    // An outing has none, also while another route is looked at; the phone's route has it in the panel.
    val isPicking = state.model.picking.isActive
    if (onMenu != null && !state.navigator.workout.isRunning && !isPicking) {
        MapIconButton(
            icon = painterResource(R.drawable.ic_menu),
            description = stringResource(R.string.menu),
            isDarkMap = state.isDarkMap,
            modifier = Modifier.centeredAt(width / 2 - diagonal, height / 2 - diagonal),
            onClick = onMenu,
        )
    }
    val right = Modifier.centeredAt(width / 2 + diagonal, height / 2 - diagonal)
    if (isPicking || state.showsPlaceCard) {
        MapIconButton(
            icon = painterResource(R.drawable.ic_close),
            description = stringResource(R.string.close),
            isDarkMap = state.isDarkMap,
            modifier = right,
            onClick = if (isPicking) state.model::cancelPicking else state::clearSelection,
        )
    } else {
        PositionButton(state, right)
    }
    ZoomButtons(state)
}

// "My position", its own sign: the position's arrow, the north only while the map turns, as on watchOS.
@Composable
private fun PositionButton(state: AppState, modifier: Modifier) {
    val positionLabel = R.string.core_my_position
    val main =
        if (state.hasBottomAction) null else rememberMainAction(positionLabel, state::tapPosition)
    MapButton(
        description = stringResource(positionLabel),
        isDarkMap = state.isDarkMap,
        modifier = modifier.then(main?.modifier ?: Modifier),
        onClick = state::tapPosition,
    ) {
        val face =
            @Composable { PositionButtonFace(state.north, state.isFollowing && state.isMapTurned, state.isFollowing) }
        if (main == null) face() else main.Hint(face)
    }
}

// The +/- buttons, a setting: one under the other, placed by the core among the other controls
// (wearable::screen::GetZoomButtonsFrame); none while off or with no room between the others.
@Composable
private fun ZoomButtons(state: AppState) {
    val isOn = state.settings.zoomButtons
    val density = LocalDensity.current
    DisposableEffect(isOn, density) {
        state.model.setZoomButtons(with(density) { if (isOn) ZOOM_CELL.toPx() to (ZOOM_CELL * 2).toPx() else null })
        onDispose { state.model.setZoomButtons(null) }
    }
    val frame = state.zoomButtons
    if (!isOn || frame[2] <= frame[0]) return
    // Not among the controls by their own frames: their place is one (MapFit).
    CompositionLocalProvider(LocalMapControls provides null) {
        ZoomButtonPair(state, IntOffset(frame[0].roundToInt(), frame[1].roundToInt()))
    }
}

// The core leaves the gap between what is drawn, and the target of the button above comes lower: that of the plus
// starts under it and goes down to the minus's circle, that of the minus goes on from there.
@Composable
private fun ZoomButtonPair(state: AppState, at: IntOffset) {
    val target = touchTarget()
    val top = (target - MAP_CIRCLE) / 2 - ZOOM_BUTTONS_GAP
    val middle = minOf(top + target, ZOOM_CELL + (ZOOM_CELL - MAP_CIRCLE) / 2)
    Box(Modifier.offset { at }) {
        ZoomButton(state, isIn = true, top, middle - top)
        ZoomButton(state, isIn = false, middle, target)
    }
}

// Its target from the top of the pair down, its circle in the middle of its cell there.
@Composable
private fun ZoomButton(state: AppState, isIn: Boolean, top: Dp, height: Dp) {
    val description = stringResource(if (isIn) R.string.zoom_in else R.string.zoom_out)
    val circle = (if (isIn) 0.dp else ZOOM_CELL) + (ZOOM_CELL - MAP_CIRCLE) / 2
    Box(
        modifier =
            Modifier
                .offset((ZOOM_CELL - touchTarget()) / 2, top)
                .size(touchTarget(), height)
                .semantics { contentDescription = description }
                .clickable(role = Role.Button, onClick = if (isIn) state.model::zoomIn else state.model::zoomOut),
        contentAlignment = Alignment.TopCenter,
    ) {
        MapCircle(state.isDarkMap, Modifier.offset(y = circle - top)) {
            MapIcon(painterResource(if (isIn) R.drawable.ic_plus else R.drawable.ic_minus))
        }
    }
}

// A MapButton with its center at the point.
@Composable
private fun Modifier.centeredAt(x: Dp, y: Dp) = offset(x - touchTarget() / 2, y - touchTarget() / 2)

// wearable::screen::kZoomButtonsGapPoints.
private val ZOOM_BUTTONS_GAP = 4.dp
private val ZOOM_CELL = 48.dp
private val RING_SIZE = 58.dp
private val RING_WIDTH = 5.dp

// watchOS green on a dark screen.
private const val RING_TRACK_ALPHA = 0.35f
private const val FULL_TURN = 360f
private const val QUARTER_TURN = 90f

// The card over the bottom of the round screen, its corners inside the circle: 70 % wide fits where the chord is
// that wide, 15 % above the bottom with the card's two lines.
private const val CARD_WIDTH_SHARE = 0.70f
private const val CARD_BOTTOM_SHARE = 0.15f
private val CARD_GAP = 2.dp

// A notice right under the clock and the buttons, where the round screen is nearly its full width.
private const val GUIDANCE_TOP_SHARE = 0.28f

private const val MS_PER_S = 1000.0

// The free width there: to the rim on both sides, less the margins.
private const val NOTICE_LEFT_SHARE = 0.07f
private const val NOTICE_RIGHT_SHARE = 0.93f
private val NOTICE_GAP = 4.dp
private const val HINT_SIDE_SHARE = 0.12f
private val BUTTON_CIRCLE = 32.dp
private val RIM = 4.dp
private val SHADE_HEIGHT = 64.dp
private const val COS_45 = 0.7071f
private const val ZOOM_PER_ROTARY_STEP = 0.25f
private const val TICK_ZOOM = 0.5

// Where a swipe up begins, and how far it goes.
private const val SWIPE_EDGE_SHARE = 0.15f
private const val SWIPE_SHARE = 0.12f

// MapScreen.swift: black at 55 % under the clock on the light map, 35 % on the dark one.
private const val LIGHT_SHADE = 0.55f
private const val DARK_SHADE = 0.35f
