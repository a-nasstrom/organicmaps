package app.organicmaps.wear.route

import android.location.Location
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.NoticeNative
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.map.MapModel
import java.util.Locale
import java.util.UUID

/**
 * Follows the route of the [Navigator], as Navigator.swift does after the start: each position goes to the core's
 * guidance, whose state the panels show and the taps tell; off the route for sure, the route is built again from the
 * user, off the approach, the approach. Main thread; the core's work on the router's one.
 */
internal class Guide(
    private val navigator: Navigator,
    private val router: RouterThread,
    private val model: MapModel,
    private val taps: TurnTaps,
    val voice: VoiceGuide,
) {
    /** What is told for a few seconds over the next turn. */
    enum class Passing { ROUTE_START, STOP_REACHED, MARK_REACHED, DAYLIGHT, AHEAD }

    /** The guidance at the last position; null until the first one. */
    var state by mutableStateOf<NavigationState?>(null)
        private set
    var isRerouting by mutableStateOf(false)
        private set

    /**
     * No way back was found six times in a row (wearable::RouteRebuild): still tried after the longest pause and some
     * way moved; [retryRebuild] tries at once.
     */
    var couldNotRebuild by mutableStateOf(false)
        private set

    /** [couldNotRebuild] because the watch has no map here: "No map here: the route cannot be rebuilt". */
    var isNoMapToRebuild by mutableStateOf(false)
        private set
    var passing by mutableStateOf<Passing?>(null)
        private set

    /** What lies ahead on the route, found once it is followed or built again. */
    var ahead by mutableStateOf(Ahead())
        private set
    private var nearPoint: AheadPoint? = null

    /** The next stop, passed by and left behind: the map's card asks whether to skip it. */
    val missedStop = MissedStop(navigator)

    // The route on without these stops is being built: the old one is followed until it is there.
    private var leaving = emptyList<UUID>()
    private val isNextLeaving get() = navigator.stops.firstOrNull()?.let { it.id in leaving } == true

    /** The next stop, only while going: the finish is never skipped. */
    val stopToSkip: Navigator.Point?
        get() =
            navigator.stops.firstOrNull()?.takeIf {
                navigator.phase == Navigator.Phase.NAVIGATING && navigator.canRemoveStop && !isNextLeaving
            }

    /** Meters of the route done; null on the approach and before the first position. */
    val passedMeters: Double?
        get() {
            val now = state?.takeIf { !it.isOnApproach } ?: return null
            return navigator.route?.let { it.distanceMeters - now.routeMetersLeft }
        }

    /**
     * The way from the user to a place ahead, with the approach while on it: at the user's pace with the rests, and the
     * route's climbing.
     */
    data class Way(val meters: Double, val seconds: Double, val ascent: Double)

    fun wayTo(point: AheadPoint): Way? {
        val (meters, seconds) = router.wayTo(point.routeMeters) ?: return null
        val passed = passedMeters ?: 0.0
        val ascent =
            navigator.route?.elevation?.let {
                RouterNative.nativeAscent(it.distances, it.cumAscents, passed, point.routeMeters)
            } ?: 0.0
        return Way(meters, seconds, ascent)
    }

    /** The state, the next turn or the way changed: for what shows the navigation outside the app. */
    var onProgress: (() -> Unit)? = null

    /** What to do now: the guidance's state, else the next turn. Null before the first position. */
    fun step(): GuidanceStep? {
        val now = state
        val told = passingStep()
        val asked = missedStop.asked
        return when {
            isRerouting && asked == null -> GuidanceStep.Rerouting

            told == GuidanceStep.RouteStart || told == GuidanceStep.StopReached -> told

            asked != null -> GuidanceStep.StopMissed(navigator.letterOf(asked.id), asked.meters)

            now == null -> null

            now.isWrongWay -> GuidanceStep.WrongWay

            now.isOffRoute -> GuidanceStep.OffRoute(now.rejoinMeters, now.rejoinCourse)

            // Until the turn is emphasised, as over the map.
            told != null && !now.isTurnPanelDue -> told

            now.onRoute -> GuidanceStep.NextTurn(now)

            else -> null
        }
    }

    /** What is told for a few seconds, whatever else goes on; a mark reached, after the guidance is over. */
    fun passingStep(): GuidanceStep? = when (passing) {
        Passing.ROUTE_START -> GuidanceStep.RouteStart
        Passing.STOP_REACHED -> GuidanceStep.StopReached
        Passing.MARK_REACHED -> GuidanceStep.MarkReached
        Passing.DAYLIGHT -> navigator.daylight?.let { GuidanceStep.Daylight(it) }
        Passing.AHEAD -> nearPoint?.let { GuidanceStep.Near(it) }
        null -> null
    }

    private val main = Handler(Looper.getMainLooper())
    private val endPassing =
        Runnable {
            passing = null
            onProgress?.invoke()
        }

    // Tells this guidance's results from an earlier one's.
    private var session = 0
    private var isUpdating = false

    // A position that came while the guidance was busy with the last one: guided by next.
    private var waitingLocation: Location? = null

    // When the route is built anew (wearable::RouteRebuild): one for the app's life, as the guide's, made at the first
    // guided position; 0 before.
    private var rebuild = 0L

    // The clock of the rebuilds' pauses, seconds.
    private fun monoNow() = SystemClock.elapsedRealtime() / MS_PER_S

    private var lastMinute = 0L

    // The worst light told on this way: at its start, then only a worse one.
    private var toldLight = Navigator.Light.DAY

    // While the workout is paused no position comes: the arrival counts the pause as it grows, each second.
    private val restTick =
        object : Runnable {
            override fun run() {
                if (navigator.phase != Navigator.Phase.NAVIGATING) return
                if (navigator.workout.isPaused && !navigator.isBuilding) {
                    navigator.workout.outing()?.let(router::arrivalSeconds)?.let { navigator.arrivalSeconds = it }
                    // The sunset against the arrival that grows with the pause, each minute as on the way.
                    checkEachMinute()
                    showPendingDaylight()
                }
                main.postDelayed(this, REST_TICK_MS)
            }
        }

    fun start() {
        reset()
        main.postDelayed(restTick, REST_TICK_MS)
        lastMinute = SystemClock.elapsedRealtime()
        voice.warmUp()
        findAhead()
        tellDaylight()
        // The first instruction right away, not at the next position.
        model.lastLocation?.let(::update)
    }

    /** The guidance ends: the pace learned on the way is kept for the next routes. */
    fun reset() {
        if (state != null) router.savePaces()
        ++session
        state = null
        waitingLocation = null
        isRerouting = false
        passing = null
        main.removeCallbacks(endPassing)
        main.removeCallbacks(restTick)
        if (rebuild != 0L) RouterNative.nativeRebuildReset(rebuild)
        couldNotRebuild = false
        missedStop.reset()
        leaving = emptyList()
        toldLight = Navigator.Light.DAY
        isDaylightPending = false
        ahead = Ahead()
        nearPoint = null
        voice.reset()
        model.setRouteSnap(null)
    }

    /**
     * The guidance at a position, one at a time on the router's thread. A position that comes meanwhile waits, the
     * newest only, and is guided by next: standing still no later one comes, and the last place, the pin reached, must
     * not be lost (watchos F15). So does one while another route is built on the way: on the same thread, the route
     * followed put aside.
     */
    fun update(location: Location) {
        if (navigator.phase != Navigator.Phase.NAVIGATING) return
        if (isUpdating || navigator.isBuilding) {
            // Not for the moment a position is matched in.
            if (navigator.isBuilding || waitingLocation != null) model.holdRouteSnap()
            waitingLocation = location
            return
        }
        isUpdating = true
        val number = session
        // The rests so far, as the workout's journal has them, for the arrival.
        val outing = navigator.workout.outing()
        router.run({ handle ->
            if (outing != null) {
                RouterNative.nativeSetOuting(
                    handle,
                    outing[SessionNative.Outing.ID].toLong(),
                    outing[SessionNative.Outing.MOVING_SECONDS],
                    outing[SessionNative.Outing.REST_SECONDS],
                    outing[SessionNative.Outing.DONE_METERS],
                )
            }
            NavigationState.read(
                RouterNative.nativeUpdate(
                    handle,
                    location.time / MS_PER_S,
                    location.latitude,
                    location.longitude,
                    location.accuracy.toDouble(),
                    if (location.hasSpeed()) location.speed.toDouble() else UNKNOWN,
                    if (location.hasBearing()) location.bearing.toDouble() else UNKNOWN,
                ),
            )
        }) { newState ->
            isUpdating = false
            if (number == session && newState != null) didUpdate(newState, location)
            waitingLocation?.let {
                waitingLocation = null
                if (number == session) update(it)
            }
        }
    }

    /** The other route did not come: on along this one, by the position that waited. */
    fun goOn() {
        val location = waitingLocation ?: return
        waitingLocation = null
        update(location)
    }

    private fun didUpdate(newState: NavigationState, location: Location) {
        if (newState.isFinished) {
            taps.arrival()
            val text = router.arrivedText
            if (!navigator.didArrive()) show(Passing.MARK_REACHED, PASSING_MS)
            // After the navigation is over, which silences what was being said on the way.
            voice.say(text)
            return
        }
        val isAtStop = newState.isStopReached && navigator.stops.isNotEmpty()
        if (isAtStop) {
            navigator.goOnThrough(navigator.stops.drop(1))
            show(Passing.STOP_REACHED, PASSING_MS)
        }
        if (newState.isRouteStarted) {
            navigator.didReachRouteStart()
            // One under way was started long ago.
            if (!navigator.isUnderWay) show(Passing.ROUTE_START, PASSING_MS)
        }
        state = newState
        newState.arrivalSeconds?.let { navigator.arrivalSeconds = it }
        model.setRouteSnap(newState.snap)
        val isTold = tell(newState, location)
        // After the turn's tap, which it does not cut off.
        if (isAtStop) taps.arrival()
        if (!newState.isOnApproach) checkEachMinute()
        // The sunset before a place ahead, which waits for it.
        val isTapped = isTold || isAtStop
        showPendingDaylight(isTapped)
        if (!newState.isOnApproach) tellNearAhead(isTapped)
        if (leaving.isEmpty() && !navigator.isBuilding) rebuildWhenLost(newState, location)
        onProgress?.invoke()
    }

    // The taps and the voice. A stop passed by: one tap, no voice, and nothing of the way back to it until the user
    // answers. Whether there was a tap to give.
    private fun tell(newState: NavigationState, location: Location): Boolean {
        val isAskedNow = missedStop.onPosition(newState, location)
        val isMuted = missedStop.mutes(newState.notice)
        if (isAskedNow) {
            taps.play(Notice.OFF_ROUTE, Turn.NONE)
        } else if (!isMuted) {
            // A brief turn (wearable::Guidance) too: its side's tap, only its voice is left out.
            taps.play(newState.notice, newState.turn)
        }
        if (!isMuted) voice.say(newState.voiceText)
        missedStop.show(location, isNextLeaving)
        return isAskedNow || (!isMuted && newState.notice != Notice.NONE)
    }

    private fun rebuildWhenLost(newState: NavigationState, location: Location) {
        // Off it for sure where the core builds anew (Guidance: the approach, a route by the roads; a trail or a track
        // is followed, the panel leads back to it), as the phone rebuilds, when the core's pauses allow
        // (wearable::RouteRebuild).
        if (rebuild == 0L) rebuild = RouterNative.nativeRebuildCreate()
        val action =
            RouterNative.nativeRebuildOnPosition(
                rebuild,
                monoNow(),
                location.latitude,
                location.longitude,
                newState.rebuilds,
                newState.hasMapHere,
            )
        when (action) {
            RouterNative.REBUILD_BUILD -> rebuild(newState, location)

            RouterNative.REBUILD_COULD_NOT ->
                Log.i(
                    TAG,
                    if (RouterNative.nativeRebuildNoMap(rebuild)) {
                        "No map here to rebuild the route"
                    } else {
                        "No route back found six times: still trying after the longest pause and some way moved"
                    },
                )
        }
        couldNotRebuild = RouterNative.nativeRebuildCouldNot(rebuild)
        isNoMapToRebuild = couldNotRebuild && RouterNative.nativeRebuildNoMap(rebuild)
    }

    fun skipStop() {
        stopToSkip?.let(navigator::removeStop)
    }

    /**
     * On from where the user is, the way they go, through the rest of the stops. The old route is followed until the
     * new one is there, and stays with its stops when none is found: the question about a stop passed by then stands
     * again. False on the approach and without a position: the route is planned anew.
     */
    fun leaveOut(stop: Navigator.Point): Boolean {
        val finish = navigator.destination?.takeIf { state?.isOnApproach != true } ?: return false
        val location = model.lastLocation ?: return false
        if (stop.id !in leaving) goOnWithout(leaving + stop.id, finish, location)
        return true
    }

    private fun goOnWithout(left: List<UUID>, finish: Navigator.Point, location: Location) {
        leaving = left
        missedStop.show(location, isNextLeaving)
        isRerouting = true
        val number = session
        val points = pointsFrom(location, navigator.stops.filter { it.id !in left }, finish)
        val type = navigator.type
        router.run({ handle ->
            val code = buildRoute(handle, type, points, user = null, isGoingOn = true)
            code to if (code == RouteResult.SUCCESS) RouteData.of(handle) else null
        }) { result ->
            // Another route meanwhile, by the user, or one more stop taken out: its route is without all of them.
            if (number != session || left != leaving) return@run
            leaving = emptyList()
            isRerouting = false
            val (code, route) = result ?: (RouteResult.ERROR to null)
            if (route == null) {
                if (code != RouteResult.CANCELLED) navigator.errorMessage = code.messageKey
                missedStop.show(model.lastLocation ?: location, isHidden = false)
                return@run
            }
            if (rebuild != 0L) RouterNative.nativeRebuildReset(rebuild)
            val next = navigator.stops.firstOrNull()
            navigator.goOnThrough(navigator.stops.filter { it.id !in left })
            if (navigator.stops.firstOrNull() != next) missedStop.reset()
            follow(route, location)
        }
    }

    private fun pointsFrom(location: Location, stops: List<Navigator.Point>, finish: Navigator.Point) =
        listOf(location.latitude to location.longitude) + stops.map { it.lat to it.lon } + (finish.lat to finish.lon)

    private fun follow(route: RouteData, location: Location, hasNewLine: Boolean = true) {
        navigator.didRebuild(route)
        if (hasNewLine) findAhead()
        // The latest position, not the one from before the build: an old one would begin the quiet seconds after
        // the new route in the past (review 5, P2-1).
        update(model.lastLocation ?: location)
    }

    /**
     * A recovered route whose build failed, while the workout goes on: whether to build it again now, by the rebuilds'
     * pauses (wearable::RouteRebuild), as a route lost off it; then [didRetry].
     */
    fun retriesResume(location: Location): Boolean {
        if (rebuild == 0L) rebuild = RouterNative.nativeRebuildCreate()
        val action = RouterNative.nativeRebuildOnPosition(
            rebuild,
            monoNow(),
            location.latitude,
            location.longitude,
            true,
            true,
        )
        return action == RouterNative.REBUILD_BUILD
    }

    fun didRetry(success: Boolean) {
        if (rebuild != 0L) RouterNative.nativeRebuildOnBuilt(rebuild, monoNow(), success)
    }

    /** The user asks to try again after [couldNotRebuild]: at the next position off the route, from the first pause. */
    fun retryRebuild() {
        if (rebuild != 0L) RouterNative.nativeRebuildRetry(rebuild)
        couldNotRebuild = false
    }

    private fun rebuild(state: NavigationState, location: Location) {
        val onlyApproach = state.isOnApproach
        val isInBreak = state.isInBreak
        val finish =
            navigator.destination ?: run {
                RouterNative.nativeRebuildOnBuilt(rebuild, monoNow(), false)
                return
            }
        isRerouting = true
        // A new approach quietly: the route is not entered yet, nothing is said off it (run G2), as on watchOS; nor
        // in a break of a way back, where the way was only a proposal; nor while the user is asked about a stop.
        if (!onlyApproach && !isInBreak && !missedStop.isAsked) voice.say(router.recalculatingText)
        val number = session
        val start = location.latitude to location.longitude
        val points = pointsFrom(location, navigator.stops, finish)
        val type = navigator.type
        router.run({ handle ->
            val code =
                when {
                    onlyApproach ->
                        RouteResult.entries[RouterNative.nativeBuildApproach(handle, start.first, start.second)]

                    // Another way over it, the rest as it was.
                    isInBreak ->
                        RouteResult.entries[RouterNative.nativeRebuildWayBack(handle, start.first, start.second)]

                    else -> buildRoute(handle, type, points, user = null)
                }
            if (code == RouteResult.SUCCESS) RouteData.of(handle) else null
        }) { route ->
            if (number != session) return@run
            isRerouting = leaving.isNotEmpty()
            RouterNative.nativeRebuildOnBuilt(rebuild, monoNow(), route != null)
            if (route != null) follow(route, location, hasNewLine = !onlyApproach)
        }
    }

    // The finish against the sunset, at the user's pace.
    private fun checkEachMinute() {
        val now = SystemClock.elapsedRealtime()
        if (now - lastMinute < MINUTE_MS) return
        lastMinute = now
        router.savePaces()
        navigator.checkDaylight()
        tellDaylight()
    }

    private fun findAhead() {
        val marks = navigator.aheadMarks()
        val stops = navigator.stops
        val language = Locale.getDefault().language
        val number = session
        router.run({ handle ->
            AheadPoint.readAll(
                RouterNative.nativeFindAhead(
                    handle,
                    DoubleArray(marks.size) { marks[it].lat },
                    DoubleArray(marks.size) { marks[it].lon },
                    Array(marks.size) { marks[it].name },
                    DoubleArray(stops.size) { stops[it].lat },
                    DoubleArray(stops.size) { stops[it].lon },
                    language,
                ),
            )
        }) { points -> if (number == session) ahead = Ahead(points.orEmpty()) }
    }

    // A place ahead waits, not told yet, until its card can be seen; passed meanwhile, it is left out.
    private fun tellNearAhead(isTapped: Boolean) {
        if (!mayTellPassing(isTapped)) return
        nearPoint = ahead.takeNear(passedMeters ?: return) ?: return
        taps.attention()
        show(Passing.AHEAD, AHEAD_MS)
    }

    private fun tellDaylight() {
        val daylight = navigator.daylight ?: return
        if (daylight.light <= toldLight) return
        toldLight = daylight.light
        isDaylightPending = true
    }

    // A worse light to tell, until it can be seen (run G6): its 8 s and its tap begin only when there is a state to
    // show it over and no other notice or close turn hides it, as on watchOS.
    private var isDaylightPending = false

    private fun showPendingDaylight(isTapped: Boolean = false) {
        if (!isDaylightPending || !mayTellPassing(isTapped)) return
        isDaylightPending = false
        taps.attention()
        show(Passing.DAYLIGHT, DAYLIGHT_MS)
    }

    // By the core's rule; [isTapped]: this position had a tap of its own.
    private fun mayTellPassing(isTapped: Boolean): Boolean {
        val now = state ?: return false
        val events = navigator.workout.events
        return NoticeNative.nativeMayTellPassing(
            metersToTurn = now.metersToTurn,
            isBicycle = navigator.type == RouteType.BICYCLE,
            isTurnPanelDue = now.isTurnPanelDue,
            isTapped = isTapped,
            isNoticeShown =
                passing != null || events.lapNotice != null || events.markNotice != null,
            isRouteLost = isRerouting || now.isWrongWay || now.isOffRoute,
        )
    }

    private fun show(what: Passing, millis: Long) {
        passing = what
        main.removeCallbacks(endPassing)
        main.postDelayed(endPassing, millis)
    }

    private companion object {
        const val TAG = "Guide"
        const val UNKNOWN = -1.0
        const val MS_PER_S = 1000.0
        const val MINUTE_MS = 60_000L
        const val REST_TICK_MS = 1000L

        // "Stop reached" and "Route start" stay over the next turn this long, the daylight longer.
        const val PASSING_MS = 4000L
        const val DAYLIGHT_MS = 8000L
        const val AHEAD_MS = 6000L
    }
}
