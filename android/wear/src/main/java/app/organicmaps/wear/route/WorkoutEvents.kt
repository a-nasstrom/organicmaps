package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/** A lap of a workout: its length and its moving time. */
internal data class Lap(val meters: Double, val seconds: Double)

/**
 * The laps a workout tells, as the core's session finds them: the one that just ended shown a few seconds. Main thread.
 */
internal class WorkoutEvents(private val onLap: () -> Unit) {
    /** The lap that just ended: its number and itself. */
    var lapNotice by mutableStateOf<Pair<Int, Lap>?>(null)
        private set

    var countsLaps by mutableStateOf(false)
        private set

    private val main = Handler(Looper.getMainLooper())
    private val endNotice = Runnable { lapNotice = null }

    fun begin(countsLaps: Boolean) {
        end()
        this.countsLaps = countsLaps
    }

    fun end() {
        main.removeCallbacks(endNotice)
        lapNotice = null
        countsLaps = false
    }

    fun tell(number: Int, lap: Lap) {
        lapNotice = number to lap
        main.removeCallbacks(endNotice)
        main.postDelayed(endNotice, NOTICE_MS)
        onLap()
    }

    private companion object {
        const val NOTICE_MS = 6000L
    }
}
