package app.organicmaps.wear.map

import android.location.Location
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.core.motionCode

/**
 * Moving and lost for the position's mark, by the workout's own stop (wearable::PositionTracker): before a workout
 * runs; while it does, its session's (review 2 R3-9). Checked again when they change without a position: [onCheck]
 * then.
 */
internal class MarkTracker(private val onMovingChanged: () -> Unit, private val onCheck: () -> Unit) {
    private val tracker = WearMapNative.nativeTrackerCreate()
    private var workoutMark: WorkoutMark? = null

    /** Moving now, by the workout's own stop: the course is the arrow's only then. */
    var isMoving = false
        private set
    var isPositionLost = false
        private set
    private val handler = Handler(Looper.getMainLooper())
    private val check =
        Runnable {
            update()
            onCheck()
        }

    fun setBicycle(isBicycle: Boolean) = WearMapNative.nativeTrackerBicycle(tracker, isBicycle)

    fun setMotion(isStill: Boolean?) {
        WearMapNative.nativeTrackerMotion(tracker, motionCode(isStill))
        update()
    }

    fun setPlan(distanceFilterMeters: Double, isGpsResting: Boolean) {
        WearMapNative.nativeTrackerPlan(tracker, distanceFilterMeters, isGpsResting, now())
        update()
    }

    fun onFix(location: Location) {
        WearMapNative.nativeTrackerFix(
            tracker,
            location.latitude,
            location.longitude,
            location.elapsedRealtimeNanos / NS_PER_S,
            if (location.hasAccuracy()) location.accuracy.toDouble() else Double.NaN,
            if (location.hasSpeed()) location.speed.toDouble() else Double.NaN,
            if (location.hasSpeedAccuracy()) location.speedAccuracyMetersPerSecond.toDouble() else Double.NaN,
        )
    }

    /** The running workout's moving and lost, null once it ends; its way of travel for the tracker too. */
    fun setWorkoutMark(mark: WorkoutMark?) {
        workoutMark = mark
        mark?.let { WearMapNative.nativeTrackerBicycle(tracker, it.isBicycle) }
        update()
    }

    // Moving and lost now, by the core; checked again when they change without a position. Times of the clock that
    // counts in sleep, as the positions'.
    fun update() {
        val state = WearMapNative.nativeTrackerState(tracker, now())
        val wasMoving = isMoving
        val mark = workoutMark
        isMoving = mark?.isMoving ?: (state[0] != 0.0)
        isPositionLost = mark?.isLost ?: (state[1] != 0.0)
        if (isMoving != wasMoving) onMovingChanged()
        handler.removeCallbacks(check)
        val next = state[2]
        if (!next.isNaN()) {
            handler.postDelayed(check, ((next - now()).coerceAtLeast(0.0) * MS_PER_S).toLong() + CHECK_LATE_MS)
        }
    }

    private fun now(): Double = SystemClock.elapsedRealtimeNanos() / NS_PER_S

    private companion object {
        const val NS_PER_S = 1e9
        const val MS_PER_S = 1000.0

        // A little after the change is due.
        const val CHECK_LATE_MS = 50L
    }
}
