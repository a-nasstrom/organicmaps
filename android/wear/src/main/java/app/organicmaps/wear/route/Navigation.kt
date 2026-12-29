package app.organicmaps.wear.route

import app.organicmaps.wear.R
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** The next turn (WatchTurn in the watchOS app's protocol, in its order). */
internal enum class Turn(val icon: Int, val side: Side = Side.NONE) {
    NONE(R.drawable.ic_turn_straight),
    STRAIGHT(R.drawable.ic_turn_straight),
    RIGHT(R.drawable.ic_turn_right, Side.RIGHT),
    SHARP_RIGHT(R.drawable.ic_turn_sharp_right, Side.RIGHT),
    SLIGHT_RIGHT(R.drawable.ic_turn_slight_right, Side.RIGHT),
    LEFT(R.drawable.ic_turn_left, Side.LEFT),
    SHARP_LEFT(R.drawable.ic_turn_sharp_left, Side.LEFT),
    SLIGHT_LEFT(R.drawable.ic_turn_slight_left, Side.LEFT),
    U_TURN_LEFT(R.drawable.ic_turn_u_left, Side.LEFT),
    U_TURN_RIGHT(R.drawable.ic_turn_u_right, Side.RIGHT),
    ENTER_ROUNDABOUT(R.drawable.ic_turn_roundabout),
    LEAVE_ROUNDABOUT(R.drawable.ic_turn_roundabout),
    STAY_ON_ROUNDABOUT(R.drawable.ic_turn_roundabout),
    START_AT_END_OF_STREET(R.drawable.ic_turn_straight),
    DESTINATION(R.drawable.ic_route_finish),
    EXIT_HIGHWAY_LEFT(R.drawable.ic_turn_slight_left, Side.LEFT),
    EXIT_HIGHWAY_RIGHT(R.drawable.ic_turn_slight_right, Side.RIGHT),
    ;

    enum class Side { NONE, LEFT, RIGHT }
}

/** What to tell by a tap on the wrist (wearable::RouteFollower::Notice, in its order). */
internal enum class Notice {
    NONE,
    APPROACHING,
    TURN,
    TURN_AROUND,
    OFF_ROUTE,
    BACK_ON_ROUTE,
    ROUTE_START,
}

/** The guidance at a position (wearable::RouteFollower::State). */
internal data class NavigationState(
    val onRoute: Boolean,
    val isFinished: Boolean,
    val isStopReached: Boolean,
    val isWrongWay: Boolean,
    /** Off the route for sure, not a position or two of drift, as the screens show it: not in a break of a way back. */
    val isOffRoute: Boolean,
    /**
     * On the way to the route's start: [metersLeft] and [secondsLeft] are to it, the arrival the whole way; shown "to
     * the start" (run G7).
     */
    val isOnApproach: Boolean,
    val notice: Notice,
    val turn: Turn,
    /** The turn after the next one when it follows soon. */
    val thenTurn: Turn,
    val roundaboutExit: Int,
    val metersToTurn: Double,
    /** What is shown as left: to the route's end, on the approach to its start; off them with the way back. */
    val metersLeft: Double,
    /** Moving time, at the user's pace. */
    val secondsLeft: Double,
    /** Of the route itself from the user's point on it, without the way back: for the way done along it. */
    val routeMetersLeft: Double,
    /** Of the route passed, from 0 to 1. */
    val completion: Double,
    /** The point of the route's line to show the user at, with the route's course there; null off it. */
    val snap: Snap?,
    /** Where to rejoin the route ahead: how far and which way, degrees from the north, negative when not known. */
    val rejoinMeters: Double,
    val rejoinCourse: Double,
    /**
     * For the panel: how far the route is, from the first position off it; null on it and where another way is no
     * mistake.
     */
    val metersToRoute: Double?,
    /** Along the route to its next stop; null without one. */
    val metersToStop: Double? = null,
    val nextStreet: String,
    /** What to say now; empty for nothing. */
    val voiceText: String,
    /** The approach ended here: the route begins, and a workout that waited for it, whatever the notice. */
    val isRouteStarted: Boolean = false,
    /** Off the way for sure where a new one is built (the approach, a route by the roads; not a track). */
    val rebuilds: Boolean = false,
    /** A close turn already told as the previous turn's "then", soon after a reroute: no voice, its side's tap. */
    val isBrief: Boolean = false,
    /** The next turn in full, not only its sign: near it, or a few seconds after it was told (the core's rule). */
    val isTurnPanelDue: Boolean = false,
    /** Where it rebuilds: the watch has the map there to build from (no later try is started without it). */
    val hasMapHere: Boolean = true,
    /**
     * To the finish with the user's rests (wearable::RestRatio): [secondsLeft], on the approach with the route's time
     * after it, with the rests; the arrival is now + this. The phone's turn: its own time left, none when it sent none.
     */
    val arrivalSeconds: Double? = null,
    /** In a break of a way back: the way there is the map's proposal, off it a new one is built, nothing is told. */
    val isInBreak: Boolean = false,
) {
    /** [isHeld]: of an earlier position, the guidance waits; its [course] turns nothing then. */
    data class Snap(val lat: Double, val lon: Double, val course: Double, val isHeld: Boolean = false)

    companion object {
        /** The layout of WearRouter::Update; null for an empty buffer, without a route. */
        fun read(bytes: ByteArray): NavigationState? {
            if (bytes.isEmpty()) return null
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            val flags = buffer.int

            fun flag(bit: Int) = flags and (1 shl bit) != 0
            return NavigationState(
                onRoute = flag(ON_ROUTE),
                isFinished = flag(FINISHED),
                isStopReached = flag(STOP_REACHED),
                isWrongWay = flag(WRONG_WAY),
                isOffRoute = flag(OFF_ROUTE),
                isOnApproach = flag(ON_APPROACH),
                notice = Notice.entries[buffer.int],
                turn = Turn.entries[buffer.int],
                thenTurn = Turn.entries[buffer.int],
                roundaboutExit = buffer.int,
                metersToTurn = buffer.double,
                metersLeft = buffer.double,
                secondsLeft = buffer.double,
                routeMetersLeft = buffer.double,
                completion = buffer.double,
                snap = Snap(buffer.double, buffer.double, buffer.double).takeIf { flag(SNAPPED) },
                rejoinMeters = buffer.double,
                rejoinCourse = buffer.double,
                metersToRoute = buffer.double.takeUnless { it.isNaN() },
                metersToStop = buffer.double.takeUnless { it.isNaN() },
                nextStreet = buffer.text(),
                voiceText = buffer.text(),
                isRouteStarted = flag(ROUTE_STARTED),
                rebuilds = flag(REBUILDS),
                isBrief = flag(BRIEF),
                isTurnPanelDue = flag(TURN_PANEL_DUE),
                hasMapHere = flag(HAS_MAP_HERE),
                arrivalSeconds = buffer.double,
                isInBreak = flag(IN_BREAK),
            )
        }

        private const val ON_ROUTE = 0
        private const val FINISHED = 1
        private const val STOP_REACHED = 2
        private const val WRONG_WAY = 3
        private const val SNAPPED = 4
        private const val OFF_ROUTE = 5
        private const val ON_APPROACH = 6
        private const val ROUTE_STARTED = 7
        private const val REBUILDS = 8
        private const val BRIEF = 9
        private const val TURN_PANEL_DUE = 10
        private const val HAS_MAP_HERE = 11
        private const val IN_BREAK = 12
    }
}

/**
 * The arrival shown, in seconds from now: the watch's own while it guides ([own] its state, [ownArrival] the arrival
 * with the rests), else the phone's while its route is shown ([phoneArrival]: the time left it sent), else none. As
 * Navigator.shownArrivalSeconds on watchOS.
 */
internal fun shownArrivalSeconds(own: NavigationState?, ownArrival: Double, phoneArrival: Double?): Double? =
    if (own != null) ownArrival else phoneArrival
