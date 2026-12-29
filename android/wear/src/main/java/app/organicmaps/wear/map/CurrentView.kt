package app.organicmaps.wear.map

import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import app.organicmaps.wear.core.WearMapNative
import kotlin.math.abs

/**
 * The view by the appearance setting or the sun (wearable::GetCurrentView), as MapModel.updateView on watchOS. [onDue]
 * is called once, when the sun next rises or sets, also without a new position: no polling.
 */
internal class CurrentView(private val onDue: () -> Unit) {
    private val handler = Handler(Looper.getMainLooper())
    private val due = Runnable { onDue() }
    private var askedAt: Pair<Double, Double>? = null

    // By the clock that goes on while the watch sleeps, the handler's stands then.
    private var dueAt = Long.MAX_VALUE

    /** The user's last position of the time before, latitude and longitude, until the first one comes. */
    var lastPlace: Pair<Double, Double>? = null

    /** Now, at the position, else the last known one, else the saved [center] of the map. */
    fun at(appearance: Appearance, position: Pair<Double, Double>?, center: Pair<Double, Double>?): View {
        val place = position ?: lastPlace ?: center
        askedAt = place
        val (view, seconds) =
            WearMapNative.nativeCurrentView(appearance.ordinal, place?.first ?: Double.NaN, place?.second ?: Double.NaN)
        handler.removeCallbacks(due)
        dueAt = if (seconds > 0) SystemClock.elapsedRealtime() + seconds * MS_PER_S else Long.MAX_VALUE
        if (seconds > 0) handler.postDelayed(due, seconds * MS_PER_S)
        return View.entries[view.toInt()]
    }

    /**
     * To ask again as a position comes: the first one, one far from where the sun was asked of, as it rises and sets at
     * another time there, or the change is due and the watch slept through it.
     */
    fun isOutdated(lat: Double, lon: Double): Boolean {
        val place = askedAt ?: return true
        return abs(place.first - lat) > FAR_DEGREES || abs(place.second - lon) > FAR_DEGREES ||
            SystemClock.elapsedRealtime() >= dueAt
    }

    private companion object {
        const val MS_PER_S = 1000L

        // Four minutes of the sun along the equator.
        const val FAR_DEGREES = 1
    }
}
