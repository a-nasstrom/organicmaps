package app.organicmaps.wear.route

import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.DraftNative
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.MapCamera
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * A route the user makes of points on the map (docs/WEARABLES_FEATURES.md, "A route by points"), as RouteDraft on
 * watchOS. What a touch does and what the card tells is the core's (DraftNative); here its legs are found one after
 * another beside the navigator, which has no route yet, and the map shows it. Kept while its route is planned, to come
 * back to it. Main thread.
 */
@Suppress("TooManyFunctions")
internal class RouteDraft(
    private val navigator: Navigator,
    private val model: MapModel,
    private val renderer: MapRenderer,
    density: Float,
    /** Whether a position is to come at all. */
    private val canLocate: () -> Boolean,
    /** Its points and its card. */
    private val onChanged: () -> Unit,
) {
    /** Of the way of travel the legs were found by. */
    private data class Options(val type: RouteType, val avoidedRoads: Int, val preferences: Int) {
        constructor(type: RouteType) :
            this(type, RouterNative.nativeAvoidedRoads(type.code), RouterNative.nativePreferences(type.code))
    }

    // The core's, 0 without points.
    private var core by mutableLongStateOf(0L)
    private var options: Options? = null

    // Another one's leg may be told after it is gone.
    private var number = 0

    // The leg the router looks for.
    private var soughtLeg: Int? = null

    // The card's button became another one under the finger: not pressed again until then.
    private var isGuardedUntil = 0L
    private var wasOpen = false
    private var hasLines = false

    /** Null without points. */
    var state by mutableStateOf<DraftState?>(null)
        private set

    /** The map before its route was shown on it whole. */
    var viewLeft: MapCamera? = null

    /** The cross would lose more than a point: asked first. */
    var isAsking by mutableStateOf(false)

    /** The route is to start at the user, whose position is not known: asked whether to start at the first point. */
    var isAskingForStart by mutableStateOf(false)

    /** The route asked about is a round one. */
    var isRoundAsked = false

    /** The position waited for is there: the route is to be made now, a round one or not. */
    var onAwaited: ((isRound: Boolean) -> Unit)? = null

    /** On an accepted point within so much. */
    val tapReachPx by lazy { (DraftNative.nativeTapReachPoints() * density).toFloat() }

    val exists: Boolean get() = core != 0L

    /** On the map: not while its route is planned or waits for the position, nor during an outing. */
    val isOpen: Boolean
        get() =
            exists && navigator.phase == Navigator.Phase.IDLE && !navigator.workout.isRunning &&
                navigator.waitingDestination == null

    /** What the map shows of it. */
    val shown: DraftState? get() = state?.takeIf { isOpen }

    val isButtonGuarded: Boolean get() = SystemClock.uptimeMillis() < isGuardedUntil

    /** Every point of it and all the way between them. */
    val outline: FloatArray get() = if (exists) DraftNative.nativeOutline(core) else FloatArray(0)

    /** Of the first point, accepted. */
    fun start(first: Navigator.Point) {
        destroy()
        core = DraftNative.nativeCreate(first.bytes())
        ++number
        wasOpen = isOpen
        DraftNative.nativeSetCanLocate(core, canLocate())
        setUser()
        didChange()
    }

    /** At the user rather than at its first point; their position may be waited for. */
    fun startAt(user: Boolean) = changeByButton { DraftNative.nativeSetStartsAtUser(it, user) }

    /** Another route is planned, or the guidance starts. */
    fun drop() {
        if (!exists) return
        destroy()
        isAsking = false
        isAskingForStart = false
        didChange()
    }

    /** With the session: nothing is drawn any more. */
    fun release() = destroy()

    /** The position moved. */
    fun userMoved() {
        if (!isOpen || !setUser()) return
        show()
        takeAwaited()
    }

    /** The location access or the location was turned on or off. */
    fun locationChanged() {
        if (!exists) return
        DraftNative.nativeSetCanLocate(core, canLocate())
        show()
    }

    /** A route is planned, waits, started or is gone, or a workout is. */
    fun routeChanged() {
        if (navigator.phase == Navigator.Phase.NAVIGATING) drop()
        if (wasOpen == isOpen) return
        wasOpen = isOpen
        // Not told while it was not open.
        setUser()
        show()
    }

    /** The router has other maps. */
    fun mapsChanged() {
        if (!exists) return
        DraftNative.nativeForgetLegs(core)
        show()
    }

    /** The points stay on the map; any touch of them ends it. */
    fun waitForUser() {
        changeByButton { DraftNative.nativeWaitForUser(it, isRoundAsked) }
        // It came during the question.
        takeAwaited()
    }

    fun makeRoute(isRound: Boolean, isFromFirstPoint: Boolean): RoutePoints? {
        if (!exists) return null
        return RoutePoints.read(DraftNative.nativeMakeRoute(core, isRound, isFromFirstPoint))
    }

    /** Those of the route planned of them, as it was closed. True when one of them is new. */
    fun setRoute(route: RoutePoints): Boolean {
        val known = places()
        change { DraftNative.nativeSetRoute(it, route.bytes()) }
        return !known.containsAll(places())
    }

    /** On an accepted point within [radiusMeters] of the finger, or the pin comes to the [target]. */
    fun tap(finger: Pair<Double, Double>, radiusMeters: Double, target: Navigator.Point) {
        change { DraftNative.nativeTap(it, finger.first, finger.second, radiusMeters, target.bytes()) }
        // The map stays as it is, moved only as far as a point at the screen's edge needs.
        model.setFocus(state?.pin?.let { it.lat to it.lon }, movesLeast = true)
    }

    /** A long tap: the mark in the map's middle, over what is under the finger; without one the map stays. */
    fun pick(at: Pair<Double, Double>?) {
        if (shown?.canPut != true) return
        change(DraftNative::nativeStopWaiting)
        model.startPicking(at)
    }

    fun put(point: Navigator.Point) = change { DraftNative.nativePut(it, point.bytes()) }

    fun accept() = changeByButton(DraftNative::nativeAccept)

    fun remove() = changeByButton(DraftNative::nativeRemove)

    /** One step back; with more to lose the user is asked. */
    fun close() {
        when (state?.cross) {
            DraftCross.BACK -> change(DraftNative::nativeBack)
            DraftCross.ASK -> isAsking = true
            DraftCross.END, null -> drop()
        }
    }

    private fun change(touch: (Long) -> Unit) {
        if (!exists) return
        touch(core)
        didChange()
    }

    private fun changeByButton(touch: (Long) -> Unit) {
        isGuardedUntil = SystemClock.uptimeMillis() + (DraftNative.nativeButtonGuardSeconds() * MS_PER_S).toLong()
        change(touch)
    }

    private fun takeAwaited() {
        if (!isOpen) return
        val awaited = DraftNative.nativeTakeAwaited(core)
        if (awaited >= 0) onAwaited?.invoke(awaited == 1)
    }

    // True when that changes something.
    private fun setUser(): Boolean {
        val (lat, lon) = model.myPosition()?.takeIf { exists && canLocate() } ?: return false
        return DraftNative.nativeSetUser(core, lat, lon)
    }

    private fun places(): Set<Pair<Double, Double>> {
        if (!exists) return emptySet()
        val bytes = DraftNative.nativeRoute(core, false)
        return ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).points().mapTo(HashSet()) { it.lat to it.lon }
    }

    private fun destroy() {
        if (exists) DraftNative.nativeDestroy(core)
        core = 0L
    }

    private fun didChange() {
        if (exists && DraftState.read(DraftNative.nativeState(core)).isEmpty) destroy()
        show()
    }

    private fun show() {
        if (isOpen) {
            val now = Options(navigator.type)
            if (now != options) DraftNative.nativeForgetLegs(core)
            options = now
        } else if (exists) {
            DraftNative.nativeStopWaiting(core)
        }
        state = if (exists) DraftState.read(DraftNative.nativeState(core)) else null
        if (isOpen || hasLines) renderer.setDraft(if (isOpen) DraftNative.nativeLines(core) else ByteArray(0))
        hasLines = isOpen
        onChanged()
        findLegs()
    }

    private fun findLegs() {
        val sought = soughtLeg
        if (sought != null) {
            // Of a point moved on, or of a draft dropped. The navigator stops it for a route of its own.
            val isAwaited = exists && DraftNative.nativeIsAwaited(core, sought)
            if (!isAwaited && navigator.phase == Navigator.Phase.IDLE) navigator.router.cancel()
            return
        }
        val leg = shown?.leg ?: return
        val type = options?.type ?: return
        val asking = number
        soughtLeg = leg.id
        navigator.router.run({ router ->
            val (from, to) = leg.from to leg.to
            RouterNative.nativeFindDraftLeg(router, type.code, from.first, from.second, to.first, to.second)
        }) { found ->
            soughtLeg = null
            if (take(found ?: 0L, leg.id, asking)) show() else findLegs()
        }
    }

    private fun take(found: Long, leg: Int, asking: Int): Boolean {
        if (found == 0L) return false
        if (exists && asking == number) return DraftNative.nativeSetLeg(core, leg, found)
        DraftNative.nativeDropLeg(found)
        return false
    }

    private companion object {
        const val MS_PER_S = 1000
    }
}
