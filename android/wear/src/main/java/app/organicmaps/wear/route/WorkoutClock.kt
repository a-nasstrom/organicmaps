package app.organicmaps.wear.route

import kotlin.math.max

/** The moving time of a workout: it stands while the workout is paused. Times in milliseconds of one clock. */
internal class WorkoutClock(private val startedAt: Long) {
    private var paused = 0L
    private var pausedAt: Long? = null

    fun pause(at: Long) {
        if (pausedAt == null) pausedAt = at
    }

    fun resume(at: Long) {
        paused += max(at - (pausedAt ?: return), 0)
        pausedAt = null
    }

    fun seconds(now: Long): Double = max((pausedAt ?: now) - startedAt - paused, 0) / MS_PER_S

    private companion object {
        const val MS_PER_S = 1000.0
    }
}
