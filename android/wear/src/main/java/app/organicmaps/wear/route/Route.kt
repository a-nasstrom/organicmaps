package app.organicmaps.wear.route

import app.organicmaps.wear.R
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import kotlin.math.max

/**
 * The ways of travel, as the watchOS app's WatchRouteType and in its order. The code crosses to the core
 * (wear::RouteType) and is kept in settings and the journal: 2 was the car and 3 public transport, gone from the
 * watches.
 */
internal enum class RouteType(val code: Int, val icon: Int) {
    PEDESTRIAN(0, R.drawable.ic_route_pedestrian),
    BICYCLE(1, R.drawable.ic_route_bicycle),

    /** Straight lines through the points: its length, without roads, maps or time. */
    RULER(4, R.drawable.ic_route_ruler),
    ;

    /**
     * The next turn is told in full, with its street, from this near on: some half a minute before it (our choice);
     * farther its small sign is enough, the map is what is looked at.
     */
    val closeTurnMeters: Double
        get() =
            when (this) {
                BICYCLE -> 150.0
                else -> 60.0
            }

    /** The heart rate, the steps and the calories are measured on it: the ruler only measures its lines. */
    val isMeasured: Boolean get() = this != RULER

    /** Guidance follows it; the ruler only measures. */
    val isNavigable: Boolean get() = this != RULER

    companion object {
        /** On foot or by bicycle, to a place or along a track. */
        val TRAVELLED = listOf(PEDESTRIAN, BICYCLE)

        /** The watchOS picker's order. */
        val PICKER_ORDER = listOf(PEDESTRIAN, BICYCLE, RULER)

        /** A kept code: the car's or public transport's, gone from the watches, or an unknown one is null. */
        fun of(code: Int): RouteType? = entries.firstOrNull { it.code == code }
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

    fun altitudeAt(distance: Float): Float {
        val index = distances.indexOfFirst { it >= distance }
        if (index < 0) return altitudes.last()
        if (index == 0) return altitudes[0]
        val step = distances[index] - distances[index - 1]
        val share = if (step > 0) (distance - distances[index - 1]) / step else 0f
        return altitudes[index - 1] + (altitudes[index] - altitudes[index - 1]) * share
    }

    override fun equals(other: Any?): Boolean = other is Elevation &&
        distances.contentEquals(other.distances) &&
        altitudes.contentEquals(other.altitudes)

    override fun hashCode(): Int = distances.contentHashCode() * 31 + altitudes.contentHashCode()

    companion object {
        private const val NOISE_METERS = 5f

        /** The layout of WriteElevation in WearRouter.cpp; null without heights. */
        fun read(buffer: ByteBuffer): Elevation? {
            val count = buffer.int
            val distances = FloatArray(count)
            val altitudes = FloatArray(count)
            for (i in 0 until count) {
                distances[i] = buffer.float
                altitudes[i] = buffer.float
            }
            return Elevation(
                distances,
                altitudes,
                ascent = buffer.double,
                descent = buffer.double,
                minAltitude = buffer.int,
                maxAltitude = buffer.int,
                hikingGrade = buffer.int,
                cyclingGrade = buffer.int,
            ).takeIf { count > 0 }
        }
    }
}

/** The surfaces and the kinds of ways of a route, in meters (wearable::RouteComposition's orders). */
internal data class Composition(val surfaceMeters: List<Double>, val wayMeters: List<Double>) {
    companion object {
        /** The layout of WriteComposition in WearRouter.cpp; null off the roads. */
        fun read(buffer: ByteBuffer): Composition? {
            if (buffer.get().toInt() == 0) return null
            return Composition(List(buffer.int) { buffer.double }, List(buffer.int) { buffer.double })
        }
    }
}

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
            val elevation = Elevation.read(buffer)
            return RouteData(line, distance, time, approach, elevation, Composition.read(buffer))
        }
    }
}

/** Its count, then latitude and longitude pairs. */
internal fun ByteBuffer.latLons(): FloatArray = FloatArray(int * 2) { float }

/** Its length in UTF-8, then the bytes. */
internal fun ByteBuffer.text(): String = ByteArray(int).also(::get).decodeToString()
