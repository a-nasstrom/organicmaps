package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/**
 * A navigation waiting for a recent position to start from (wearable::Guidance::IsFreshForStart, review 9 P1-5): told
 * on the screen, with a fresh position asked for ([onAsk]) while it waits. One the user asked for ends unstarted after
 * [WAIT_MS], not to begin by itself long after; a route gone on with (a recovery, the phone's) waits on. As on watchOS.
 */
internal class PositionWait(private val onAsk: (Boolean) -> Unit) {
    var isWaiting by mutableStateOf(false)
        private set

    private val handler = Handler(Looper.getMainLooper())
    private val expire = Runnable(::end)

    fun begin(expires: Boolean) {
        if (isWaiting) return
        isWaiting = true
        onAsk(true)
        if (expires) handler.postDelayed(expire, WAIT_MS)
    }

    fun end() {
        if (!isWaiting) return
        isWaiting = false
        handler.removeCallbacks(expire)
        onAsk(false)
    }

    companion object {
        const val WAIT_MS = 120_000L
    }
}
