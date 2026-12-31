package app.organicmaps.wear.map

import android.location.Location
import android.os.SystemClock
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.NavigationState

/**
 * The watch's look and the user's way, smoothed by the core as on watchOS (wearable::PositionHeading): the compass and
 * the GPS course each by a time-weighted circular mean, the course trusted from 1.0 m/s until below 0.5 m/s and held
 * under that, the course of the last positions when the GPS gives none. [update] reads them at the time now. Times of
 * the clock that counts in sleep, as the positions'.
 */
internal class PositionHeading {
    private val heading = WearMapNative.nativeHeadingCreate()

    /** Where the watch looks, degrees clockwise from the true north; null without a compass. */
    var look: Double? = null
        private set

    /** The GPS's speed, else the speed of the last positions while fresh; negative when not known. */
    var speed = -1.0
        private set

    /** The last way known at all, only for the mark of an outing that knows nothing better; negative when none is. */
    var lastWay = -1.0
        private set

    /** Nothing glides until the next reading: no more steps are worth drawing. */
    var isSettled = true
        private set

    fun setCompassFilter(degrees: Double) = WearMapNative.nativeHeadingCompassFilter(heading, degrees)

    fun setDistanceFilter(meters: Double) = WearMapNative.nativeHeadingDistanceFilter(heading, meters)

    /** False when the reading is not taken: a change under the filter. */
    fun onCompass(degrees: Double): Boolean = WearMapNative.nativeHeadingCompass(heading, degrees, now())

    /** Whether the user moves, by the session or the map's tracker (its same stop). */
    fun setMoving(isMoving: Boolean) = WearMapNative.nativeHeadingMoving(heading, isMoving, now())

    /**
     * Where the user goes: along the route while on it, else the last trusted course, held while slower; negative
     * before the first one.
     */
    fun wayCourse(snap: NavigationState.Snap?): Double =
        WearMapNative.nativeHeadingWayCourse(heading, routeCourse(snap))

    /** The way the user goes along the route, negative off it. */
    fun routeCourse(snap: NavigationState.Snap?): Double = snap?.takeUnless { it.isHeld }?.course ?: -1.0

    /** The snap while the guidance waits: none once the user goes another way than the route went there. */
    fun hold(snap: NavigationState.Snap?): NavigationState.Snap? =
        snap?.takeIf { WearMapNative.nativeHeadingStillAlong(heading, it.course) }?.copy(isHeld = true)

    /** An outing goes on: it begins without the course held from before it. */
    fun setOuting(isOuting: Boolean) {
        WearMapNative.nativeHeadingOuting(heading, isOuting)
        update()
    }

    fun stopCompass() {
        WearMapNative.nativeHeadingStopCompass(heading)
        update()
    }

    fun onFix(location: Location) {
        WearMapNative.nativeHeadingFix(
            heading,
            location.latitude,
            location.longitude,
            if (location.hasAccuracy()) location.accuracy.toDouble() else Double.NaN,
            if (location.hasBearing()) location.bearing.toDouble() else Double.NaN,
            if (location.hasSpeed()) location.speed.toDouble() else Double.NaN,
            location.elapsedRealtimeNanos / NS_PER_S,
        )
    }

    fun update() {
        val state = WearMapNative.nativeHeadingState(heading, now())
        look = state[0].takeIf { it >= 0 }
        speed = state[1]
        lastWay = state[2]
        isSettled = state[3] != 0.0
    }

    /** The core's heading at the time now, for the mark's glide (GlideNative). */
    fun <T> read(block: (heading: Long, now: Double) -> T): T = block(heading, now())

    private fun now(): Double = SystemClock.elapsedRealtimeNanos() / NS_PER_S

    private companion object {
        const val NS_PER_S = 1e9
    }
}
