package app.organicmaps.wear.route

import app.organicmaps.wear.R
import app.organicmaps.wear.core.OtherWaysNative
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.RouteParts
import java.nio.ByteBuffer
import java.nio.ByteOrder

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
    /**
     * The climb from the start to each point, filtered once as [ascent] (its last value): every climb told along it.
     */
    val cumAscents: FloatArray,
    val ascent: Double,
    val descent: Double,
    val minAltitude: Int,
    val maxAltitude: Int,
    /** 1 easy to 5, as wearable::GetHikingGrade and GetCyclingGrade. */
    val hikingGrade: Int,
    val cyclingGrade: Int,
) {
    val length: Float get() = distances.lastOrNull() ?: 0f

    /** The climbing left: the core's, as every climb told along the route (wearable::GetAscentBetween; D1). */
    fun ascentLeft(metersLeft: Double): Double =
        RouterNative.nativeAscent(distances, cumAscents, length - metersLeft, length.toDouble())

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
        /** The layout of WriteElevation in WearRouter.cpp; null without heights. */
        fun read(buffer: ByteBuffer): Elevation? {
            val count = buffer.int
            val distances = FloatArray(count)
            val altitudes = FloatArray(count)
            val cumAscents = FloatArray(count)
            for (i in 0 until count) {
                distances[i] = buffer.float
                altitudes[i] = buffer.float
                cumAscents[i] = buffer.float
            }
            return Elevation(
                distances,
                altitudes,
                cumAscents,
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
    /** The route's and the approach's time with the user's rests (wearable::RestRatio): the arrival is now + this. */
    var arrivalSeconds = timeSeconds + approach.timeSeconds
        private set

    /** Of a way back, from and to in meters along the line: there it is only the map's proposal. */
    var breaks = DoubleArray(0)
        private set

    /** Its segments over the ground, off any way, by their first points in the line: drawn dashed. */
    var ground = IntArray(0)
        private set

    /** The user's position was known as it was built: from a chosen start, else, [LateApproach] is still to come. */
    var isApproachKnown = true

    /** By the roads between its points: others may be looked for ([OtherWays]). */
    var mayHaveOtherWays = false

    /** Those it is another way than, for the file of the route followed (wearable::Guidance::GetKnownRoads). */
    var knownRoads = ""

    /** For the map, with the [name] of a trail or a track. */
    fun parts(name: String) = RouteParts(breaks, ground, name)

    companion object {
        /** The route the router keeps, on its thread; null for none. */
        fun of(router: Long): RouteData? =
            read(RouterNative.nativeRouteData(router), RouterNative.nativeBreaks(router))?.apply {
                ground = RouterNative.nativeGround(router)
                mayHaveOtherWays = OtherWaysNative.nativeMayHave(router)
                knownRoads = OtherWaysNative.nativeKnownRoads(router)
            }

        /** The layout of WearRouter::GetRouteData; null for an empty buffer. */
        fun read(bytes: ByteArray, breaks: DoubleArray = DoubleArray(0)): RouteData? {
            if (bytes.isEmpty()) return null
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            val line = buffer.latLons()
            val distance = buffer.double
            val time = buffer.double
            val approach = Approach(buffer.latLons(), distanceMeters = buffer.double, timeSeconds = buffer.double)
            val elevation = Elevation.read(buffer)
            return RouteData(line, distance, time, approach, elevation, Composition.read(buffer)).apply {
                arrivalSeconds = buffer.double
                this.breaks = breaks
            }
        }
    }
}

/** Its count, then latitude and longitude pairs. */
internal fun ByteBuffer.latLons(): FloatArray = FloatArray(int * 2) { float }

/** Its length in UTF-8, then the bytes. */
internal fun ByteBuffer.text(): String = ByteArray(int).also(::get).decodeToString()
