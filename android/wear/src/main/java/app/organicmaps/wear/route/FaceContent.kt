package app.organicmaps.wear.route

import java.util.concurrent.TimeUnit
import kotlin.math.abs

/**
 * What the watch face and the tile tell of an outing. The system takes a new content late, once in five minutes on
 * average for the face and in 20 seconds for the tile, so only what stays true meanwhile: the arrival, not what is left
 * nor the next turn.
 */
internal sealed interface FaceContent {
    data object Rest : FaceContent

    /** Only its sign: the way done would be late. */
    data class Recording(val type: RouteType) : FaceContent

    /** [done] of the route, from 0 to 1. The arrival is not known while the user [isPaused] it. */
    data class Route(val name: String, val arrivalMillis: Long, val done: Double, val isPaused: Boolean = false) :
        FaceContent

    /** To be sent in place of [shown]: a start, an end, a pause, another route at once, the rest when it [isTime]. */
    fun isDue(shown: FaceContent, isTime: Boolean): Boolean {
        val isSame = this is Route && shown is Route && name == shown.name && isPaused == shown.isPaused
        if (!isSame) return this != shown
        if (!isTime) return false
        val isOther = abs(minute(arrivalMillis) - minute(shown.arrivalMillis)) >= ARRIVAL_MINUTES
        return (isOther && !isPaused) || abs(done - shown.done) >= DONE_STEP
    }

    companion object {
        private const val ARRIVAL_MINUTES = 2

        // A steady arrival would leave the ring where it was.
        private const val DONE_STEP = 0.05

        private fun minute(millis: Long) = TimeUnit.MILLISECONDS.toMinutes(millis)

        fun of(outing: Outing, nowMillis: Long): FaceContent = when (outing) {
            is Outing.None -> Rest

            is Outing.Recording -> Recording(outing.type)

            is Outing.Route -> {
                val arrival = nowMillis + (outing.arrivalSeconds * TimeUnit.SECONDS.toMillis(1)).toLong()
                Route(outing.name, arrival, outing.state?.completion ?: 0.0, outing.standing == Standing.PAUSED)
            }
        }
    }
}
