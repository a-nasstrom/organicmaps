package app.organicmaps.wear.route

import android.location.Location
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.EventsNative
import kotlin.math.max
import kotlin.math.min

/** A lap of a workout: its length and its moving time. */
internal data class Lap(val meters: Double, val seconds: Double)

/**
 * What a workout notices on its own, by the core's rules: that the user stands and moves off, a lap done, the start
 * again. The GPS is silent while the user stands, so that a stop is also looked for by the clock. Main thread.
 */
internal class WorkoutEvents(private val listener: Listener) {
    interface Listener {
        /** The moment in SystemClock.elapsedRealtime. */
        fun onPaused(paused: Boolean, at: Long)

        fun onLap()

        fun onBackAtStart()
    }

    /** What is looked for, as the settings and the kind of the workout tell. */
    data class Options(val autoPause: Boolean, val isBicycle: Boolean, val lapMeters: Double)

    /** The lap that just ended, shown a few seconds: its number and itself. */
    var lapNotice by mutableStateOf<Pair<Int, Lap>?>(null)
        private set

    var countsLaps by mutableStateOf(false)
        private set

    /** Those marked by hand, for the summary. */
    var handLaps: List<Lap> = emptyList()
        private set

    private val main = Handler(Looper.getMainLooper())
    private val endNotice = Runnable { lapNotice = null }
    private val tick =
        object : Runnable {
            override fun run() {
                if (handle == 0L) return
                val now = SystemClock.elapsedRealtime()
                if (EventsNative.nativeTick(handle, now / MS_PER_S) == EventsNative.PAUSED) {
                    // The watch may have slept since: the user stopped about when the positions did.
                    listener.onPaused(true, min(now, lastPositionAt + SILENT_MS))
                }
                main.postDelayed(this, TICK_MS)
            }
        }
    private var handle = 0L
    private var hasStart = false
    private var beganAt = 0L
    private var lastPositionAt = 0L

    fun begin(options: Options) {
        end()
        handle = EventsNative.nativeCreate(options.autoPause, options.isBicycle, options.lapMeters)
        countsLaps = options.lapMeters > 0
        handLaps = emptyList()
        hasStart = false
        beganAt = SystemClock.elapsedRealtime()
        lastPositionAt = beganAt
        if (options.autoPause) main.postDelayed(tick, TICK_MS)
    }

    fun end() {
        main.removeCallbacks(tick)
        main.removeCallbacks(endNotice)
        lapNotice = null
        countsLaps = false
        if (handle != 0L) EventsNative.nativeDestroy(handle)
        handle = 0L
    }

    fun movement(location: Location) {
        if (handle == 0L) return
        // The first one may be from long before the start: the user is not standing since then.
        val at = max(location.elapsedRealtimeNanos / NANOS_PER_MS, beganAt)
        lastPositionAt = at
        val event =
            EventsNative.nativePosition(
                handle,
                location.latitude,
                location.longitude,
                at / MS_PER_S,
                if (location.hasSpeed()) location.speed.toDouble() else UNKNOWN,
                location.accuracy.toDouble(),
            )
        if (event != 0) listener.onPaused(event == EventsNative.PAUSED, at)
    }

    /** The way and the moving time so far. */
    fun progress(meters: Double, seconds: Double) {
        if (countsLaps) EventsNative.nativeLap(handle, meters, seconds, byHand = false)?.let(::tell)
    }

    fun markLap(meters: Double, seconds: Double) {
        val lap = EventsNative.nativeLap(handle, meters, seconds, byHand = true) ?: return
        handLaps = handLaps + Lap(lap[1], lap[2])
        tell(lap)
    }

    /** A position of a workout without a route, which may end where it began. */
    fun checkStart(start: Pair<Double, Double>, location: Location, seconds: Double) {
        if (!hasStart) EventsNative.nativeSetStart(handle, start.first, start.second)
        hasStart = true
        if (EventsNative.nativeIsBackAtStart(handle, location.latitude, location.longitude, seconds)) {
            listener.onBackAtStart()
        }
    }

    private fun tell(lap: DoubleArray) {
        lapNotice = lap[0].toInt() to Lap(lap[1], lap[2])
        main.removeCallbacks(endNotice)
        main.postDelayed(endNotice, NOTICE_MS)
        listener.onLap()
    }

    private companion object {
        const val MS_PER_S = 1000.0
        const val NANOS_PER_MS = 1_000_000L
        const val UNKNOWN = -1.0
        const val TICK_MS = 2000L
        const val NOTICE_MS = 6000L

        // The longest the core waits for a position before it is a stop (AutoPause, on foot).
        const val SILENT_MS = 15_000L
    }
}
