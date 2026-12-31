package app.organicmaps.wear.route

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.SessionNative

/**
 * 3, 2, 1 before an outing (wearable::start_countdown): the numbers for the screen, a tap for each, then the start,
 * with the wrist down too. As StartCountdown in the watchOS app. Main thread.
 */
internal class StartCountdown(context: Context, private val taps: TurnTaps) {
    /** A number, how much of the ring there is around it as it comes and the seconds until the next one. */
    data class Shown(val number: Int, val ringShare: Float, val nextSeconds: Double)

    /** Over the whole screen, null without a countdown. */
    var shown by mutableStateOf<Shown?>(null)
        private set

    val isRunning: Boolean get() = shown != null

    /** Whether the core asks for one, by the user's setting and an outing that runs already. */
    var isNeeded: (isOutingRunning: Boolean) -> Boolean = { false }

    /** It began with the way of travel of the outing to start, or, null, is over: the positions and the sensors. */
    var onChanged: ((RouteType?) -> Unit)? = null

    private val handler = Handler(Looper.getMainLooper())
    private val step = Runnable { step(secondsSince(beganMs)) }
    private var beganMs = 0L
    private var onStart: (() -> Unit)? = null

    // The handler's clock stands in the watch's sleep.
    private val wakeLock by lazy {
        context
            .getSystemService(PowerManager::class.java)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, WAKE_LOCK)
            .apply { setReferenceCounted(false) }
    }

    /** Counts down to [onStart], or calls it now when none is needed, unless [isAlways]. */
    fun run(type: RouteType, isOutingRunning: Boolean, isAlways: Boolean = false, onStart: () -> Unit) {
        if (isRunning) return
        if (!isAlways && !isNeeded(isOutingRunning)) return onStart()
        this.onStart = onStart
        beganMs = SystemClock.elapsedRealtime()
        wakeLock.acquire(WAKE_MS)
        onChanged?.invoke(type)
        step(0.0)
    }

    /** The outing begins at once: a tap on the screen. */
    fun skip() {
        if (isRunning) step(Double.POSITIVE_INFINITY)
    }

    /** No outing begins. */
    fun cancel() {
        if (!isRunning) return
        handler.removeCallbacks(step)
        shown = null
        onStart = null
        wakeLock.release()
        onChanged?.invoke(null)
    }

    private fun step(seconds: Double) {
        handler.removeCallbacks(step)
        val values = SessionNative.nativeCountdownStep(seconds, shown?.number ?: 0)
        taps.countdown(values[SessionNative.Countdown.TAP].toInt())
        val number = values[SessionNative.Countdown.NUMBER].toInt()
        if (number > 0) {
            val nextSeconds = values[SessionNative.Countdown.NEXT_SECONDS]
            shown = Shown(number, values[SessionNative.Countdown.RING_SHARE].toFloat(), nextSeconds)
            handler.postDelayed(step, (nextSeconds * MS_PER_S).toLong() + 1)
            return
        }
        // First the outing, which goes on with the service, the positions and the sensors.
        onStart?.invoke()
        cancel()
    }

    private fun secondsSince(ms: Long) = (SystemClock.elapsedRealtime() - ms) / MS_PER_S

    private companion object {
        const val MS_PER_S = 1000.0
        const val WAKE_LOCK = "organicmaps:countdown"
        const val WAKE_MS = 5000L
    }
}
