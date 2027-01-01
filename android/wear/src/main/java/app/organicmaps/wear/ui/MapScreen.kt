package app.organicmaps.wear.ui

import android.view.HapticFeedbackConstants
import android.view.View
import android.view.ViewConfiguration
import androidx.activity.compose.BackHandler
import androidx.activity.compose.LocalActivity
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.absolutePadding
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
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
import androidx.compose.ui.AbsoluteAlignment
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.rotary.onRotaryScrollEvent
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onPlaced
import androidx.compose.ui.layout.positionInParent
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.DpSize
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.view.ViewCompat
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.AskedStop
import app.organicmaps.wear.map.CardOnTheWay
import app.organicmaps.wear.map.MapSurfaceView
import app.organicmaps.wear.map.MapTouches
import app.organicmaps.wear.map.coordinateAt
import app.organicmaps.wear.route.MissedStop
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.isBuilding
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.roundToInt
import kotlinx.coroutines.delay

/**
 * The map with its buttons, as the watchOS app's MapScreen: the menu at the top left (during an outing the panel in its
 * place opens the outing's cards, as a swipe up from the bottom does), the position at the top right, the zoom
 * button after it when the setting asks for it ([ZoomDial]), a shade under the clock. The crown or
 * the bezel zooms with a tick at every half level; a double tap toggles two zooms.
 */
@Composable
internal fun MapScreen(state: AppState, isOnTop: Boolean, links: MapLinks) {
    val view = LocalView.current
    val scrollFactor = ViewConfiguration.get(LocalContext.current).scaledVerticalScrollFactor
    val focus = remember { FocusRequester() }
    val stepBack = stepBack(state)
    val density = LocalDensity.current.density
    val isRound = LocalConfiguration.current.isScreenRound
    val controls = remember(density, isRound) { MapControls { state.model.setControls(it, density, isRound) } }
    DisposableEffect(state.model) { onDispose { state.model.fit.controlsGone() } }
    BoxWithConstraints(
        modifier =
            Modifier
                .fillMaxSize()
                .onPlaced { controls.map = it }
                .onRotaryScrollEvent { event ->
                    // Clockwise zooms in, as the Digital Crown does; a quarter level per step of the crown.
                    val before = state.model.zoomTarget
                    state.model.zoomBy((event.verticalScrollPixels / scrollFactor * ZOOM_PER_ROTARY_STEP).toDouble())
                    if (floor(state.model.zoomTarget / TICK_ZOOM) != floor(before / TICK_ZOOM)) {
                        view.performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                    }
                    true
                }.focusRequester(focus)
                .focusable()
                .swipeFromEdge(MapEdge.BOTTOM, state.isSwipedToCards, links.route)
                .swipeFromEdge(MapEdge.LEFT, stepBack != null, onSwipe = { stepBack?.invoke() }),
    ) {
        MapSurface(state, isOnTop)
        // The panel's part of the width also with the wrist down: the map is not moved by it.
        val panel = state.outingPanel(isRound)
        SideEffect { state.model.panelWidth = panel?.share ?: 0.0 }
        val onCard = tellCardOnTheWay(state, panel?.share)
        if (state.ambient == null) {
            CompositionLocalProvider(LocalMapControls provides controls, LocalNoticeSeen provides isOnTop) {
                MapButtons(state, maxWidth, maxHeight, links.menu.takeIf { panel == null })
                panel?.let { OutingPanelView(state, it, links) }
                state.longPressAt?.let { LongPressRing(it) }
                MapCards(state, panel, DpSize(maxWidth, maxHeight), links, onCard)
            }
        }
    }
    // The crown's events go to the focused screen: back on top, the map takes them again (F3). The map stays composed
    // under the screens opened over it, so a first composition's request is not enough.
    LaunchedEffect(isOnTop) { if (isOnTop) focus.requestFocus() else state.openZoomDial(false) }
    // Left for a route or the summary: no point is chosen any more.
    val isLeft = state.navigator.isBuilding || state.navigator.arrival != null
    LaunchedEffect(isLeft) { if (isLeft) state.model.cancelPicking() }
    BackFromMap(state, links, stepBack)
}

// The map itself, with what a screen reader tells of it.
@Composable
private fun MapSurface(state: AppState, isOnTop: Boolean) {
    val mapLabel = stringResource(R.string.map)
    val directionLabel = stringResource(R.string.watch_direction)
    val spokenWays = remember { SpokenWays(state::chooseOtherWay) }
    AndroidView(
        factory = { context ->
            MapSurfaceView(context, state.renderer, state.model, MapTouchHandler(state)).also {
                it.addSpokenActions(state)
            }
        },
        modifier = Modifier.fillMaxSize(),
        update = {
            it.isOnTop = isOnTop
            spokenWays.tell(it, state.navigator.otherWays.found)
            it.contentDescription =
                listOfNotNull(mapLabel, state.direction.drawn?.let { drawn -> "$directionLabel ${drawn.distance}" })
                    .joinToString(", ")
        },
    )
}

// Its card is shown, not waiting under what the user opened.
private val AppState.askedStop: MissedStop.Asked?
    get() = navigator.guide.missedStop.asked?.takeIf { openCard is OpenCard.MissedStop }

// Tells the map of the way back built on the way, and of the stop with the card's place, which the modifier takes: in
// the map, which moves as a whole while a screen over it goes. Kept as the panel's part is, with the wrist down.
@Composable
private fun tellCardOnTheWay(state: AppState, panelShare: Double?): Modifier {
    val asked = state.askedStop
    val isBuilding = state.navigator.coming != null
    var top by remember(asked?.id, panelShare) { mutableStateOf<Float?>(null) }
    SideEffect {
        val edge = top
        state.model.cardOnTheWay =
            when {
                isBuilding -> CardOnTheWay()
                asked == null || edge == null -> null
                else -> CardOnTheWay(AskedStop(asked.stop.lat, asked.stop.lon, edge.toDouble()))
            }
    }
    return Modifier.onGloballyPositioned { if (asked != null) top = it.positionInParent().y }
}

// The cross's step, or the dial's: what a swipe from the left edge does over the map, as over the other screens. Null
// with nothing to close.
private fun stepBack(state: AppState): (() -> Unit)? {
    val card = state.openCard?.takeIf { it.isClosed }
    return when {
        state.ambient != null -> null
        state.isPlaceDialOpen -> ({ state.openPlaceDial(false) })
        state.isZoomDialOpen -> ({ state.openZoomDial(false) })
        card != null -> ({ state.close(card) })
        state.showsPlaceCard -> state::clearSelection
        else -> null
    }
}

// Navigating, it leads to what is left and the stop, not out of the app.
@Composable
private fun BackFromMap(state: AppState, links: MapLinks, stepBack: (() -> Unit)?) {
    val isNavigating = state.navigator.workout.isRunning
    val isBusy = state.navigator.phase != Navigator.Phase.IDLE
    val activity = LocalActivity.current
    BackHandler(enabled = stepBack != null || isNavigating || isBusy) {
        when {
            stepBack != null -> stepBack()
            isNavigating -> links.route()
            else -> activity?.moveTaskToBack(true)
        }
    }
}

// The cards over the bottom of the map: the place's own, with its dial, or the one of what else is open.
@Composable
private fun BoxScope.MapCards(
    state: AppState,
    panel: OutingPanel?,
    screen: DpSize,
    links: MapLinks,
    onCard: Modifier,
) {
    TopPanels(state, panel?.beside, screen.width, screen.height)
    val panelWidth = screen.width * (panel?.share ?: 0.0).toFloat()
    val narrow = minOf(screen.width, screen.height)
    val overButton = Modifier.placeCard(this, panelWidth, screen, bottom = touchTarget() + CARD_GAP).overMap()
    val card = state.openCard
    if (state.showsPlaceCard && card == null) {
        // Over the dial's main button. Kept under the open dial: without its frame the map would slide.
        PlaceCard(
            state,
            onOpen = links.place,
            modifier =
                if (state.isPlaceDialOpen) overButton.then(Modifier.hidden()) else overButton,
        )
        PlaceDial(state, narrow)
    }
    // Of the first point of a route by points too: it has a dial.
    val hasDial = state.isDraftStartChosen
    val overDial = if (state.isPlaceDialOpen) overButton.then(Modifier.hidden()) else overButton
    OpenMapCard(
        state,
        card,
        MapCardPlaces(narrow, panelWidth, overDial.takeIf { panelWidth > 0.dp || hasDial }, onCard),
        links,
    )
    if (hasDial) DraftStartDial(state, narrow)
    if (card is OpenCard.OfTrail) TrailFlipButtons(state, narrow, panelWidth)
    LanguageDirection {
        DraftDialogs(state)
        PhoneRouteNews(state)
    }
}

// Its place is kept for the map.
private fun Modifier.hidden() = alpha(0f).clearAndSetSemantics {}

// In the middle; beside a panel over the whole seen part of the map, up to the rim at the card's lower edge.
@Composable
private fun Modifier.placeCard(scope: BoxScope, panelWidth: Dp, screen: DpSize, bottom: Dp): Modifier {
    if (panelWidth == 0.dp) {
        val width = screen.width * CARD_WIDTH_SHARE
        return with(scope) { align(Alignment.BottomCenter) }.padding(bottom = bottom).width(width)
    }
    val isRound = LocalConfiguration.current.isScreenRound
    val rim = if (isRound) rimInset((screen.height - bottom).value, screen.width.value).dp else 0.dp
    // The panel is at the left in every language.
    return with(scope) { align(AbsoluteAlignment.BottomRight) }
        .absolutePadding(right = rim + PLACE_GAP, bottom = bottom)
        .width(screen.width - panelWidth - rim - PLACE_GAP * 2)
}

// Over the top of the map's part one notice of the outing, right under the position's button: two lines leave the
// position in the middle of the screen seen.
@Composable
private fun BoxScope.TopPanels(state: AppState, panel: SidePanel?, maxWidth: Dp, maxHeight: Dp) {
    val panelWidth = maxWidth * (panel?.share ?: 0.0).toFloat()
    val left = maxOf(panelWidth + NOTICE_GAP, maxWidth * NOTICE_LEFT_SHARE)
    val notice =
        Modifier
            .align(Alignment.TopStart)
            .padding(start = left, top = rememberTopPlaces(maxWidth, maxHeight).under)
            .width(maxWidth * NOTICE_RIGHT_SHARE - left)
    OutingNotice(state, panel, rememberRouteNotRestored(state.navigator), notice)
}

// Continue of a navigation whose route could not be read back: a recording now, told once for a while (review 7
// P1-2: an effect keyed on the flag it clears was cancelled within its delay, and the notice stayed for good).
@Composable
private fun rememberRouteNotRestored(navigator: Navigator): Boolean {
    var isTelling by remember { mutableStateOf(false) }
    LaunchedEffect(navigator) {
        tellOnce(
            isSet = { navigator.recovery.wentOnWithoutRoute },
            take = navigator.recovery::takeWithoutRoute,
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
 * The frames of what lies over the map, as Compose lays them out, in the map's pixels: it moves as a whole while a
 * screen over it comes and goes. The route's overview and a selected point keep clear of them
 * (wearable::screen::GetFreeArea). Told to [onChange] as fours of left, top, right, bottom.
 */
internal class MapControls(private val onChange: (FloatArray) -> Unit) {
    private val frames = mutableMapOf<Any, Rect>()
    var map: LayoutCoordinates? = null

    fun put(key: Any, frame: Rect) {
        if (frames.put(key, frame) != frame) tell()
    }

    /** All of them go with the map covered by another screen: what it shows is still to be clear of them. */
    fun remove(key: Any) {
        if (frames.remove(key) != null && map?.isAttached != false) tell()
    }

    private fun tell() = onChange(frames.values.flatMap { listOf(it.left, it.top, it.right, it.bottom) }.toFloatArray())
}

internal val LocalMapControls = staticCompositionLocalOf<MapControls?> { null }

/** Lies over the map: what must stay seen keeps clear of it. */
internal fun Modifier.overMap(): Modifier = composed {
    val controls = LocalMapControls.current ?: return@composed Modifier
    val key = remember { Any() }
    DisposableEffect(controls) { onDispose { controls.remove(key) } }
    Modifier.onGloballyPositioned { control ->
        controls.map?.takeIf { it.isAttached }?.let { controls.put(key, it.localBoundingBoxOf(control)) }
    }
}

// Choosing a point, the finger moves the map from the bottom too.
private val AppState.isSwipedToCards: Boolean
    get() = navigator.workout.isRunning && ambient == null && !model.picking.isActive

/** Up from the bottom the outing's cards, to the right from the left a step back; [share] of the screen's side long. */
private enum class MapEdge(val share: Float) {
    BOTTOM(share = 0.12f),
    LEFT(share = 0.25f),
    ;

    fun side(size: IntSize) = if (this == BOTTOM) size.height else size.width

    fun distance(at: Offset, size: IntSize) = if (this == BOTTOM) size.height - at.y else at.x

    /** From the edge, then along it. */
    fun parts(moved: Offset) = if (this == BOTTOM) -moved.y to moved.x else moved.x to moved.y
}

/** Over the map and the panel, which would take it for a drag; a tap there is still a tap. */
private fun Modifier.swipeFromEdge(edge: MapEdge, isEnabled: Boolean, onSwipe: () -> Unit) = composed {
    val latest by rememberUpdatedState(onSwipe)
    pointerInput(isEnabled) {
        if (!isEnabled) return@pointerInput
        val side = edge.side(size)
        awaitEachGesture {
            val down = awaitFirstDown(requireUnconsumed = false, pass = PointerEventPass.Initial)
            if (edge.distance(down.position, size) > side * SWIPE_EDGE_SHARE) return@awaitEachGesture
            var isOurs = false
            var isDone = false
            while (true) {
                val change = awaitPointerEvent(PointerEventPass.Initial).changes.firstOrNull { it.id == down.id }
                if (change == null || !change.pressed) break
                val (away, aside) = edge.parts(change.position - down.position)
                // Before the map takes it for a drag of its own.
                if (!isOurs) isOurs = away > viewConfiguration.touchSlop / 2 && away > abs(aside)
                if (isOurs) change.consume()
                if (isOurs && !isDone && away > side * edge.share) {
                    isDone = true
                    latest()
                }
            }
        }
    }
}

// The crown and the fingers are the screen reader's: what they do on the map is in its menu of actions, as on watchOS.
private fun View.addSpokenActions(state: AppState) {
    val add = { label: Int, perform: () -> Unit ->
        ViewCompat.addAccessibilityAction(this, context.getString(label)) { _, _ ->
            perform()
            true
        }
    }
    add(R.string.zoom_in, state.model::zoomIn)
    add(R.string.zoom_out, state.model::zoomOut)
    add(R.string.watch_pick_point, state::startPicking)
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
    val top = rememberTopPlaces(width, height)
    // An outing has none, also while another route is looked at; the phone's route has it in the panel.
    val isChoosing = state.model.picking.isActive || state.draft.isOpen
    if (onMenu != null && !state.navigator.workout.isRunning && !isChoosing) {
        MapIconButton(
            icon = painterResource(R.drawable.ic_menu),
            description = stringResource(R.string.menu),
            isDarkMap = state.isDarkMap,
            place = placeAt(top.left, top.leftShift),
            onClick = onMenu,
        )
    }
    val right = placeAt(top.right, top.rightShift)
    val card = state.openCard?.takeIf { it.isClosed }
    if (card != null || state.showsPlaceCard) {
        MapIconButton(
            icon = painterResource(R.drawable.ic_close),
            description = stringResource(card?.closeLabel ?: R.string.close),
            isDarkMap = state.isDarkMap,
            place = right,
            onClick = { if (card != null) state.close(card) else state.clearSelection() },
        )
    } else {
        PositionButton(state, right)
    }
    ZoomDial(state, top)
}

// "My position", its own sign: the position's arrow, a compass only while the map turns, as on watchOS.
@Composable
private fun PositionButton(state: AppState, place: MapPlace) {
    val positionLabel = R.string.core_my_position
    val main =
        if (state.hasBottomAction) null else rememberMainAction(positionLabel, state::tapPosition)
    val isLocating = state.isLocating
    val compass = state.compassFace
    val value = if (isLocating) R.string.watch_waiting_for_gps else compass?.let { DIRECTIONS[it.side] }
    val told = value?.let { stringResource(it) }?.let { Modifier.semantics { stateDescription = it } } ?: Modifier
    MapButton(
        description = stringResource(positionLabel),
        isDarkMap = state.isDarkMap,
        place = MapPlace(place.modifier.then(main?.modifier ?: Modifier).then(told), place.shift),
        onClick = state::tapPosition,
    ) {
        val face = @Composable { if (compass == null) PositionArrow(state.isFollowing) else CompassButtonFace(compass) }
        val shown = @Composable { if (isLocating) Locating(face) else face() }
        if (main == null) shown() else main.Hint(shown)
    }
}

// A MapButton with its center at the point.
@Composable
private fun placeAt(at: DpOffset, shift: DpOffset): MapPlace {
    val target = if (LocalConfiguration.current.isScreenRound) CircleShape else RectangleShape
    return MapPlace(Modifier.offset(at.x - touchTarget() / 2, at.y - touchTarget() / 2).clip(target), shift)
}

private val RING_SIZE = 58.dp
private val RING_WIDTH = 5.dp

// watchOS green on a dark screen.
private const val RING_TRACK_ALPHA = 0.35f
private const val FULL_TURN = 360f
private const val QUARTER_TURN = 90f

// The card over the bottom of the round screen, its corners inside the circle.
private const val CARD_WIDTH_SHARE = 0.70f
private val CARD_GAP = 2.dp
private val PLACE_GAP = 4.dp

private const val MS_PER_S = 1000.0

// The free width there: to the rim on both sides, less the margins.
private const val NOTICE_LEFT_SHARE = 0.07f
private const val NOTICE_RIGHT_SHARE = 0.93f
private val NOTICE_GAP = 4.dp
private val SHADE_HEIGHT = 64.dp
private const val ZOOM_PER_ROTARY_STEP = 0.25f
private const val TICK_ZOOM = 0.5

// Where a swipe up begins, and how far it goes.
// As of the other screens' swipe back.
private const val SWIPE_EDGE_SHARE = 0.15f

// MapScreen.swift: black at 55 % under the clock on the light map, 35 % on the dark one.
private const val LIGHT_SHADE = 0.55f
private const val DARK_SHADE = 0.35f
