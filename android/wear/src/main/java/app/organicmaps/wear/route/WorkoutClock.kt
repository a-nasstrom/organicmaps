package app.organicmaps.wear.route

import kotlin.math.max

/** The moving time of a workout: it stands while the workout is paused. Times in milliseconds of one clock. */
internal class WorkoutClock(private val startedAt: Long) {
    private var paused = 0L
    private var pausedAt: Long? = null

    /** From and to, in milliseconds since the start; one that goes on is not there yet. */
    var pauses: List<Pair<Long, Long>> = emptyList()
        private set

    fun pause(at: Long) {
        if (pausedAt == null) pausedAt = max(at, startedAt)
    }

    fun resume(at: Long) {
        val from = pausedAt ?: return
        pausedAt = null
        if (at <= from) return
        paused += at - from
        pauses = pauses + (from - startedAt to at - startedAt)
    }

    fun seconds(now: Long): Double = max((pausedAt ?: now) - startedAt - paused, 0) / MS_PER_S

    private companion object {
        const val MS_PER_S = 1000.0
    }
}
