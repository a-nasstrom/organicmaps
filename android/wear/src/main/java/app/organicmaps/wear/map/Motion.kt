package app.organicmaps.wear.map

import android.location.Location
import app.organicmaps.wear.core.WearMapNative
import kotlin.math.max

/**
 * The course and the speed the user moves with: the watch's own, or from the last positions when it gives none, as
 * positions from the phone or of ten meters often come: the arrow of the way then points the way walked.
 */
internal class Motion {
    /** Moving now, with the core's hysteresis (wearable::IsMoving): the course is used only then. */
    var isMoving = false
        private set

    private var derivedCourse: Double? = null
    private var derivedSpeed = UNKNOWN
    private var derivedTime = 0L
    private var anchor: Location? = null

    /** Degrees clockwise from the north while moving: courses are noisy when standing still. */
    fun course(location: Location?): Double? {
        if (location == null || !isMoving) return null
        if (location.hasBearing() && location.hasSpeed()) return location.bearing.toDouble()
        return derivedCourse.takeIf { isFresh(location) }
    }

    /** Meters per second, negative when not known. */
    fun speed(location: Location): Double = when {
        location.hasSpeed() -> location.speed.toDouble()
        derivedCourse != null && isFresh(location) -> derivedSpeed
        else -> UNKNOWN
    }

    fun update(location: Location) {
        updateDerived(location)
        isMoving = WearMapNative.nativeIsMoving(speed(location), isMoving)
    }

    /** No position came for long: standing, the GPS tells nothing within its distance filter. */
    fun stop() {
        isMoving = false
    }

    private fun updateDerived(location: Location) {
        if (location.hasBearing() && location.hasSpeed()) {
            derivedCourse = null
            anchor = location
            return
        }
        val from = anchor
        if (from == null) {
            anchor = location
            return
        }
        val meters = location.distanceTo(from).toDouble()
        val seconds = (location.millis() - from.millis()) / MS_PER_S
        // Beyond the positions' noise (our choice: their accuracy, at least ten meters).
        if (meters < max(MIN_METERS, location.accuracy.toDouble()) || seconds <= 0) {
            if (seconds * MS_PER_S > LIFETIME_MS) anchor = location
            return
        }
        // Slow ones too: whether the user moves is told by the core's hysteresis.
        derivedCourse = from.bearingTo(location).toDouble().mod(FULL_TURN)
        derivedSpeed = meters / seconds
        derivedTime = location.millis()
        anchor = location
    }

    private fun isFresh(location: Location) = location.millis() - derivedTime < LIFETIME_MS

    private fun Location.millis(): Long = elapsedRealtimeNanos / NS_PER_MS

    private companion object {
        const val UNKNOWN = -1.0
        const val MIN_METERS = 10.0
        const val LIFETIME_MS = 20_000L
        const val MS_PER_S = 1000.0
        const val NS_PER_MS = 1_000_000L
        const val FULL_TURN = 360.0
    }
}
