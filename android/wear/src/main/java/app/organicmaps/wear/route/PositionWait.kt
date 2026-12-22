package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/**
 * A navigation waiting for a recent position to start from (wearable::Guidance::IsFreshForStart, review 9 P1-5): told
 * on the screen, with a fresh position asked for ([onAsk]) while it waits. One the user asked for ends unstarted after
 * [WAIT_MS], not to begin by itself long after; a route gone on with (a recovery, the phone's) waits on. The limit is
 * counted through the watch's sleep, when the handler's clock stands: the position after it finds the wait over. As on
 * watchOS.
 */
internal class PositionWait(private val onAsk: (Boolean) -> Unit) {
    var isWaiting by mutableStateOf(false)
        private set

    /** Of a pressed Go, which leaving the planned route cancels; else of a recovered or handed over route. */
    var isAfterGo by mutableStateOf(false)
        private set

    private var startedMs = 0L
    private val handler = Handler(Looper.getMainLooper())
    private val expire = Runnable(::end)

    fun begin(isAfterGo: Boolean) {
        if (isWaiting) return
        isWaiting = true
        this.isAfterGo = isAfterGo
        startedMs = SystemClock.elapsedRealtime()
        onAsk(true)
        if (isAfterGo) handler.postDelayed(expire, WAIT_MS)
    }

    /** A position came: whether the navigation still waits for it. */
    fun isStillWaiting(): Boolean {
        if (isAfterGo && SystemClock.elapsedRealtime() - startedMs >= WAIT_MS) end()
        return isWaiting
    }

    fun end() {
        if (!isWaiting) return
        isWaiting = false
        isAfterGo = false
        handler.removeCallbacks(expire)
        onAsk(false)
    }

    companion object {
        const val WAIT_MS = 120_000L
    }
}
