package app.organicmaps.wear.route

import android.location.Location
import app.organicmaps.wear.core.WayNative
import app.organicmaps.wear.protocol.WearWorkout

/**
 * The way done since the navigation began, through routes changed on it, as the recorder of the watchOS app: how long
 * it is, where it began and the positions to go back along. Main thread.
 */
internal class WayDone {
    private var filter = 0L
    private val lats = ArrayList<Double>()
    private val lons = ArrayList<Double>()
    private val times = ArrayList<Long>()
    private val altitudes = ArrayList<Double?>()

    /** Null before the first good position. */
    val start: Pair<Double, Double>? get() = if (lats.isEmpty()) null else lats[0] to lons[0]
    val meters: Double get() = if (filter == 0L) 0.0 else WayNative.nativeMeters(filter)

    /** From here on, what was before forgotten. */
    fun begin(type: RouteType) {
        end()
        filter = WayNative.nativeCreate(type.ordinal)
    }

    fun end() {
        if (filter != 0L) WayNative.nativeDestroy(filter)
        filter = 0L
        lats.clear()
        lons.clear()
        times.clear()
        altitudes.clear()
    }

    /** With its height when the GPS knows it well. */
    fun add(location: Location, altitude: Double?) {
        if (filter == 0L) return
        val time = location.time / MS_PER_S
        if (WayNative.nativeAdd(
                filter,
                time,
                location.latitude,
                location.longitude,
                location.accuracy.toDouble(),
            )
        ) {
            lats.add(location.latitude)
            lons.add(location.longitude)
            times.add(location.time)
            altitudes.add(altitude)
        }
    }

    /** Latitude and longitude pairs from the start. */
    fun latLons() = FloatArray(lats.size * 2) { (if (it % 2 == 0) lats[it / 2] else lons[it / 2]).toFloat() }

    fun positions() = lats.indices.map { WearWorkout.Position(times[it], lats[it], lons[it], altitudes[it]) }

    /** Back the same way, from the position among the last ones nearest to the user; null without a way. */
    fun back(user: Location): FloatArray? = wayBack(lats, lons) { lat, lon ->
        val result = FloatArray(1)
        Location.distanceBetween(user.latitude, user.longitude, lat, lon, result)
        result[0]
    }

    companion object {
        private const val MS_PER_S = 1000.0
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
