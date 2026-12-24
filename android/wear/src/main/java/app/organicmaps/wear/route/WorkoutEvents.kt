package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.SessionNative
import kotlin.math.ceil

/** A lap of a workout: its length and its moving time. */
internal data class Lap(val meters: Double, val seconds: Double)

/**
 * The laps and the marks a workout tells, as the core's session finds them: a lap a few seconds from its end, a mark by
 * the core from when the screen has room for it. [session] is wearable::WorkoutSession's, 0 without one. Main thread.
 */
internal class WorkoutEvents(private val session: () -> Long, private val onTold: () -> Unit) {
    /** The lap that just ended: its number and itself. */
    var lapNotice by mutableStateOf<Pair<Int, Lap>?>(null)
        private set

    /** The mark just dropped, or the one already at this spot, still to be told: its number. */
    var markNotice by mutableStateOf<Int?>(null)
        private set

    /** The mark that waits for a position, dropped while the GPS is lost: its number. */
    var waitingMark by mutableStateOf<Int?>(null)
        private set

    // What the screen tells, a PanelNotice, and who draws it there.
    private var shownNotice = NO_NOTICE
    private var teller: Any? = null

    var countsLaps by mutableStateOf(false)
        private set

    private val main = Handler(Looper.getMainLooper())
    private val endLap = Runnable { lapNotice = null }
    private val endMark = Runnable { onNotice() }

    fun begin(countsLaps: Boolean) {
        end()
        this.countsLaps = countsLaps
    }

    fun end() {
        main.removeCallbacks(endLap)
        main.removeCallbacks(endMark)
        lapNotice = null
        markNotice = null
        waitingMark = null
        countsLaps = false
    }

    fun tell(number: Int, lap: Lap) {
        lapNotice = number to lap
        main.removeCallbacks(endLap)
        main.postDelayed(endLap, LAP_NOTICE_MS)
        onTold()
    }

    /** The user marked the place: the answer comes before a lap's notice. */
    fun tellMark() {
        lapNotice = null
        readMarks()
        onTold()
    }

    /** The marks to tell of, with each change of the session. */
    fun readMarks() {
        val handle = session()
        if (handle == 0L) return
        val (toTell, waiting) = SessionNative.nativeMarksToTell(handle).map { it.toInt() }
        markNotice = toTell.takeIf { it > 0 }
        waitingMark = waiting.takeIf { it > 0 }
    }

    /** What [teller] tells on the screen now, a PanelNotice's ordinal: the core counts the mark's time by it. */
    fun onNotice(teller: Any, notice: Int) {
        this.teller = teller
        shownNotice = notice
        onNotice()
    }

    /** [teller] is not seen any more. The screen that took its place may have told already. */
    fun onNoticeUnseen(teller: Any) {
        if (this.teller === teller) onNotice(teller, NO_NOTICE)
    }

    private fun onNotice() {
        main.removeCallbacks(endMark)
        val handle = session()
        if (handle == 0L) return
        val seconds = SessionNative.nativeOnNotice(handle, Workout.now(), shownNotice)
        readMarks()
        if (!seconds.isNaN()) main.postDelayed(endMark, ceil(seconds * MS_PER_S).toLong())
    }

    private companion object {
        const val LAP_NOTICE_MS = 6000L
        const val NO_NOTICE = 0
        const val MS_PER_S = 1000.0
    }
}
