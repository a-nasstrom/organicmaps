package app.organicmaps.wear.map

import android.location.Location
import kotlin.math.exp

/** The position as drawn, its latitude and longitude, on its way to the latest one. */
internal class ShownPosition {
    /** Null before the first position. */
    var place: Pair<Double, Double>? = null
        private set

    /** Too far to glide there, or nothing is shown yet. */
    fun isFarFrom(target: Pair<Double, Double>): Boolean {
        val shown = place ?: return true
        return metersBetween(shown.first, shown.second, target.first, target.second) > MAX_GLIDE_M
    }

    fun jumpTo(target: Pair<Double, Double>) {
        place = target
    }

    /** One step of the glide; true once it is there. */
    fun step(target: Pair<Double, Double>?, seconds: Double): Boolean {
        if (target == null) return true
        val from = place ?: target
        val share = 1 - exp(-seconds / SMOOTHING_S)
        val lat = from.first + (target.first - from.first) * share
        val lon = from.second + (target.second - from.second) * share
        val isThere = metersBetween(lat, lon, target.first, target.second) < GLIDE_DONE_M
        place = if (isThere) target else lat to lon
        return isThere
    }

    // MapModel.swift, Constants.
    private companion object {
        const val SMOOTHING_S = 0.3
        const val MAX_GLIDE_M = 300.0
        const val GLIDE_DONE_M = 0.3
    }
}

internal fun metersBetween(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
    val result = FloatArray(1)
    Location.distanceBetween(lat1, lon1, lat2, lon2, result)
    return result[0].toDouble()
}
