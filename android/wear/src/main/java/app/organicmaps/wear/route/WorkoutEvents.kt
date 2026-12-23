package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/** A lap of a workout: its length and its moving time. */
internal data class Lap(val meters: Double, val seconds: Double)

/**
 * The laps and the marks a workout tells, as the core's session finds them: the one just done shown a few seconds.
 * Main thread.
 */
internal class WorkoutEvents(private val onTold: () -> Unit) {
    /** The lap that just ended: its number and itself. */
    var lapNotice by mutableStateOf<Pair<Int, Lap>?>(null)
        private set

    /** The mark just dropped, or the one already at this spot: its number. */
    var markNotice by mutableStateOf<Int?>(null)
        private set

    /** The mark of [markNotice] waits for a position: it was dropped while the GPS is lost. */
    var isMarkWaiting by mutableStateOf(false)
        private set

    var countsLaps by mutableStateOf(false)
        private set

    private val main = Handler(Looper.getMainLooper())
    private val endNotice = Runnable { clear() }

    fun begin(countsLaps: Boolean) {
        end()
        this.countsLaps = countsLaps
    }

    fun end() {
        main.removeCallbacks(endNotice)
        clear()
        countsLaps = false
    }

    private fun clear() {
        lapNotice = null
        markNotice = null
        isMarkWaiting = false
    }

    fun tell(number: Int, lap: Lap) = tell(LAP_NOTICE_MS) { lapNotice = number to lap }

    fun tellMark(number: Int, isWaiting: Boolean) = tell(MARK_NOTICE_MS) {
        markNotice = number
        isMarkWaiting = isWaiting
    }

    // The last one done is told, alone.
    private fun tell(millis: Long, show: () -> Unit) {
        clear()
        show()
        main.removeCallbacks(endNotice)
        main.postDelayed(endNotice, millis)
        onTold()
    }

    private companion object {
        const val LAP_NOTICE_MS = 6000L
        const val MARK_NOTICE_MS = 4000L
    }
}
