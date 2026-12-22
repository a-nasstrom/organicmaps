package app.organicmaps.wear.route

import android.location.Location
import app.organicmaps.wear.protocol.WearWorkout

/**
 * The positions the workout kept for its way (the core's WorkoutRouteFilter, through its session), as the recorder of
 * the watchOS app: where it began and the positions to go back along. Main thread.
 */
internal class WayDone {
    private val lats = ArrayList<Double>()
    private val lons = ArrayList<Double>()
    private val times = ArrayList<Long>()
    private val altitudes = ArrayList<Double?>()

    // The indices of the points the way to is not counted (the core's TrackPoint::m_startsStretch).
    private val starts = ArrayList<Int>()

    val size: Int get() = lats.size

    /** Null before the first good position. */
    val start: Pair<Double, Double>? get() = if (lats.isEmpty()) null else lats[0] to lons[0]

    fun clear() {
        lats.clear()
        lons.clear()
        times.clear()
        altitudes.clear()
        starts.clear()
    }

    fun add(lat: Double, lon: Double, altitude: Double?, millis: Long, startsStretch: Boolean = false) {
        if (startsStretch) starts.add(lats.size)
        lats.add(lat)
        lons.add(lon)
        altitudes.add(altitude)
        times.add(millis)
    }

    /** The last position kept, latitude and longitude; null for none. */
    val last: Pair<Double, Double>? get() = if (lats.isEmpty()) null else lats.last() to lons.last()

    /** Latitude and longitude pairs from the start. */
    fun latLons() = FloatArray(lats.size * 2) { (if (it % 2 == 0) lats[it / 2] else lons[it / 2]).toFloat() }

    /** The indices of the points the way to is not counted: the track breaks there. */
    fun stretchStarts() = starts.toIntArray()

    fun positions() = lats.indices.map { WearWorkout.Position(times[it], lats[it], lons[it], altitudes[it]) }

    /** Back the same way, from the position among the last ones nearest to the user; null without a way. */
    fun back(user: Location): FloatArray? = wayBack(lats, lons) { lat, lon ->
        val result = FloatArray(1)
        Location.distanceBetween(user.latitude, user.longitude, lat, lon, result)
        result[0]
    }

    companion object {
        private const val RECENT = 50

        /** Latitude and longitude pairs to the start, from the nearest of the last positions, not from the last one. */
        fun wayBack(lats: List<Double>, lons: List<Double>, distance: (Double, Double) -> Float): FloatArray? {
            val recent = lats.indices.reversed().take(RECENT)
            val from = recent.minByOrNull { distance(lats[it], lons[it]) } ?: return null
            if (from < 1) return null
            return FloatArray((from + 1) * 2) { i ->
                val point = from - i / 2
                (if (i % 2 == 0) lats[point] else lons[point]).toFloat()
            }
        }
    }
}
