package app.organicmaps.wear.route

import android.content.SharedPreferences
import android.os.SystemClock

/**
 * The last position on the approach the workout does not take in: its journal keeps none there, and a navigation killed
 * on it is shown from here until the first fix (Wear OS run 2, P2-1). As watchOS's Navigator.keepApproachPosition.
 */
internal class ApproachPosition(private val prefs: SharedPreferences) {
    private var keptMs: Long? = null

    /** Each [KEEP_MS] at most: some 15 m of a walk. */
    fun keep(lat: Double, lon: Double) {
        val now = SystemClock.elapsedRealtime()
        keptMs?.let { if (now - it < KEEP_MS) return }
        keptMs = now
        prefs.edit().putString(KEY, "$lat $lon").apply()
    }

    val last: Pair<Double, Double>?
        get() {
            val values = prefs.getString(KEY, null)?.split(' ')?.mapNotNull(String::toDoubleOrNull) ?: return null
            return if (values.size == 2) values[0] to values[1] else null
        }

    fun clear() {
        keptMs = null
        prefs.edit().remove(KEY).apply()
    }

    companion object {
        const val KEEP_MS = 10_000L
        private const val KEY = "approachPosition"
    }
}
