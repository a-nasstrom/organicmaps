package app.organicmaps.wear.map

import android.location.Location
import kotlin.math.max

/**
 * The course and the speed the user moves with: the watch's own, or from the last positions when it gives none, as
 * positions from the phone or of ten meters often come: the arrow then points the way walked.
 */
internal class Motion {
    private var derivedCourse: Double? = null
    private var derivedSpeed = UNKNOWN
    private var derivedTime = 0L
    private var anchor: Location? = null

    /** Degrees clockwise from the north while moving: courses are noisy when standing still. */
    fun course(location: Location?): Double? {
        if (location == null) return null
        if (location.hasBearing() && location.hasSpeed() && location.speed >= MIN_SPEED) {
            return location.bearing.toDouble()
        }
        return derivedCourse.takeIf { isFresh(location) }
    }

    /** Meters per second, negative when not known. */
    fun speed(location: Location): Double = when {
        location.hasSpeed() -> location.speed.toDouble()
        derivedCourse != null && isFresh(location) -> derivedSpeed
        else -> UNKNOWN
    }

    fun update(location: Location) {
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
        val speed = meters / seconds
        if (speed >= MIN_SPEED) {
            derivedCourse = from.bearingTo(location).toDouble().mod(FULL_TURN)
            derivedSpeed = speed
            derivedTime = location.millis()
        } else {
            derivedCourse = null
        }
        anchor = location
    }

    private fun isFresh(location: Location) = location.millis() - derivedTime < LIFETIME_MS

    private fun Location.millis(): Long = elapsedRealtimeNanos / NS_PER_MS

    private companion object {
        const val UNKNOWN = -1.0
        const val MIN_SPEED = 0.7f
        const val MIN_METERS = 10.0
        const val LIFETIME_MS = 20_000L
        const val MS_PER_S = 1000.0
        const val NS_PER_MS = 1_000_000L
        const val FULL_TURN = 360.0
    }
}
