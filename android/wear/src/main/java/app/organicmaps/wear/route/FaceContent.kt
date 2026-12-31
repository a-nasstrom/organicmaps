package app.organicmaps.wear.route

import java.util.concurrent.TimeUnit
import kotlin.math.abs

/**
 * What the watch face tells of an outing. The system takes a new content once in five minutes on average, so only what
 * stays true meanwhile: the arrival, not what is left.
 */
internal sealed interface FaceContent {
    data object Rest : FaceContent

    /** Only its sign: the way done would be late. */
    data object Recording : FaceContent

    /** [done] of the route, from 0 to 1. */
    data class Route(val name: String, val arrivalMillis: Long, val done: Double) : FaceContent {
        /** "15:50", "9:05+1" on the next day: at most the seven characters of a small complication. */
        fun arrival(nowMillis: Long, clock: (Long) -> String): String =
            clock(arrivalMillis) + arrivalDayMark(nowMillis, arrivalMillis).trim()
    }

    /** To be sent now that [shown] is on the face since [millisSince]: a start, an end and another route at once. */
    fun isDue(shown: FaceContent, millisSince: Long): Boolean {
        if (this !is Route || shown !is Route || name != shown.name) return this != shown
        if (millisSince < UPDATE_MS) return false
        val isLater = abs(minute(arrivalMillis) - minute(shown.arrivalMillis)) >= ARRIVAL_MINUTES
        return isLater || abs(done - shown.done) >= DONE_STEP
    }

    companion object {
        private val UPDATE_MS = TimeUnit.MINUTES.toMillis(5)
        private const val ARRIVAL_MINUTES = 2

        // A steady arrival would leave the ring where it was.
        private const val DONE_STEP = 0.05

        private fun minute(millis: Long) = TimeUnit.MILLISECONDS.toMinutes(millis)

        fun of(outing: Outing, nowMillis: Long): FaceContent = when (outing) {
            is Outing.None -> Rest

            is Outing.Recording -> Recording

            is Outing.Route -> {
                val arrival = nowMillis + (outing.arrivalSeconds * TimeUnit.SECONDS.toMillis(1)).toLong()
                Route(outing.name, arrival, outing.state?.completion ?: 0.0)
            }
        }
    }
}
