package app.organicmaps.wear.route

import app.organicmaps.wear.R
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import kotlin.math.max

/** The ways of travel, as the watchOS app's WatchRouteType and in its order. */
internal enum class RouteType(val icon: Int) {
    PEDESTRIAN(R.drawable.ic_route_pedestrian),
    BICYCLE(R.drawable.ic_route_bicycle),
    CAR(R.drawable.ic_route_car),
    TRANSIT(R.drawable.ic_route_transit),

    /** Straight lines through the points: its length, without roads, maps or time. */
    RULER(R.drawable.ic_route_ruler),
    ;

    /** Guidance follows it; the ruler only measures. */
    val isNavigable: Boolean get() = this != RULER

    companion object {
        /** The watchOS picker's order. */
        val PICKER_ORDER = listOf(CAR, PEDESTRIAN, TRANSIT, BICYCLE, RULER)
    }
}

/** How a build ended (MWMWatchRouteResult). */
internal enum class RouteResult(val messageKey: Int?) {
    SUCCESS(null),
    CANCELLED(null),
    NEED_MORE_MAPS(R.string.routing_requires_all_map),
    START_NOT_FOUND(R.string.dialog_routing_start_not_determined),
    END_NOT_FOUND(R.string.dialog_routing_end_not_determined),
    ROUTE_NOT_FOUND(R.string.dialog_routing_unable_locate_route),
    ERROR(R.string.dialog_routing_system_error),
}

/** The heights along a route: points every few meters and what the chart's header tells. */
internal data class Elevation(
    val distances: FloatArray,
    val altitudes: FloatArray,
    val ascent: Double,
    val descent: Double,
    val minAltitude: Int,
    val maxAltitude: Int,
    /** 1 easy to 5, as wearable::GetHikingGrade and GetCyclingGrade. */
    val hikingGrade: Int,
    val cyclingGrade: Int,
) {
    val length: Float get() = distances.lastOrNull() ?: 0f

    /** The climbing left, counted as the route's total: changes under 5 m are noise (Navigator.remainingAscent). */
    fun ascentLeft(metersLeft: Double): Double {
        val passed = length - metersLeft
        var climbed = 0f
        var reference: Float? = null
        for (i in distances.indices.filter { distances[it] >= passed }) {
            val change = altitudes[i] - (reference ?: altitudes[i].also { reference = it })
            if (abs(change) > NOISE_METERS) {
                climbed += max(change, 0f)
                reference = altitudes[i]
            }
        }
        return climbed.toDouble()
    }

    override fun equals(other: Any?): Boolean = other is Elevation &&
        distances.contentEquals(other.distances) &&
        altitudes.contentEquals(other.altitudes)

    override fun hashCode(): Int = distances.contentHashCode() * 31 + altitudes.contentHashCode()

    private companion object {
        const val NOISE_METERS = 5f
    }
}

/** The surfaces and the kinds of ways of a route, in meters (wearable::RouteComposition's orders). */
internal data class Composition(val surfaceMeters: List<Double>, val wayMeters: List<Double>)

/** The way from the user to a chosen start, guided before the route; empty when the route starts at the user. */
internal class Approach(
    /** Latitude and longitude pairs. */
    val line: FloatArray,
    val distanceMeters: Double,
    val timeSeconds: Double,
)

/** A built route as the screens show it. */
internal class RouteData(
    /** Latitude and longitude pairs. */
    val line: FloatArray,
    val distanceMeters: Double,
    /** At the user's pace on its grades. */
    val timeSeconds: Double,
    val approach: Approach,
    val elevation: Elevation?,
    val composition: Composition?,
) {
    companion object {
        /** The layout of WearRouter::GetRouteData; null for an empty buffer. */
        fun read(bytes: ByteArray): RouteData? {
            if (bytes.isEmpty()) return null
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            val line = buffer.latLons()
            val distance = buffer.double
            val time = buffer.double
            val approach = Approach(buffer.latLons(), distanceMeters = buffer.double, timeSeconds = buffer.double)
            val count = buffer.int
            val distances = FloatArray(count)
            val altitudes = FloatArray(count)
            for (i in 0 until count) {
                distances[i] = buffer.float
                altitudes[i] = buffer.float
            }
            val elevation =
                Elevation(
                    distances,
                    altitudes,
                    ascent = buffer.double,
                    descent = buffer.double,
                    minAltitude = buffer.int,
                    maxAltitude = buffer.int,
                    hikingGrade = buffer.int,
                    cyclingGrade = buffer.int,
                ).takeIf { count > 0 }
            val composition =
                if (buffer.get().toInt() != 0) {
                    Composition(List(buffer.int) { buffer.double }, List(buffer.int) { buffer.double })
                } else {
                    null
                }
            return RouteData(line, distance, time, approach, elevation, composition)
        }

        private fun ByteBuffer.latLons(): FloatArray = FloatArray(int * 2) { float }
    }
}
