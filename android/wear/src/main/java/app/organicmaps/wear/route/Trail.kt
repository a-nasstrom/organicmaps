package app.organicmaps.wear.route

import app.organicmaps.wear.R
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** The kinds of the map's routes (WatchTrailKind in the watchOS app, in its order) and how each is followed. */
internal enum class TrailKind(val icon: Int, val routeType: RouteType) {
    FOOT(R.drawable.ic_route_pedestrian, RouteType.PEDESTRIAN),
    HIKING(R.drawable.ic_hiking, RouteType.PEDESTRIAN),
    BICYCLE(R.drawable.ic_route_bicycle, RouteType.BICYCLE),
    MOUNTAIN_BIKE(R.drawable.ic_route_bicycle, RouteType.BICYCLE),
    ;

    val isCycling: Boolean get() = routeType == RouteType.BICYCLE
}

/** A hiking, walking or cycling route of the map data: its map and its number there tell it from others. */
internal data class Trail(
    val map: String,
    val relation: Int,
    val name: String,
    val kind: TrailKind,
    val argb: Int,
    /** To its nearest road. */
    val distanceMeters: Double,
) {
    fun isSame(other: Trail?) = other != null && map == other.map && relation == other.relation

    companion object {
        /** The layout of WearRouter::FindTrails. */
        fun readAll(bytes: ByteArray): List<Trail> {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return List(buffer.int) {
                Trail(
                    map = buffer.text(),
                    relation = buffer.int,
                    name = buffer.text(),
                    kind = TrailKind.entries[buffer.int],
                    argb = buffer.int,
                    distanceMeters = buffer.double,
                )
            }
        }
    }
}

/** A trail's lines, latitude and longitude pairs, with the heights along the longest one when the maps have them. */
internal class TrailShape(
    val lines: List<FloatArray>,
    val elevation: Elevation?,
    /** Where the tapped point is on the heights. */
    val entryMeters: Double?,
) {
    companion object {
        /** The layout of WearRouter::GetTrail; null when the trail cannot be read. */
        fun read(bytes: ByteArray): TrailShape? {
            if (bytes.isEmpty()) return null
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return TrailShape(
                lines = List(buffer.int) { buffer.latLons() },
                elevation = Elevation.read(buffer),
                entryMeters = buffer.double.takeIf { it >= 0 },
            )
        }
    }
}

/** A round trip found by its length and difficulty (wearable::LoopRoute), to plan as a route through its points. */
internal class Loop(
    val points: FloatArray,
    /** Of the points: the road taken there or what is around. */
    val names: List<String>,
    val meters: Double,
    val ascent: Double,
    /** 1 easy to 5. */
    val grade: Int,
    /** Its shape, a few dozen latitude and longitude pairs from the start. */
    val outline: FloatArray,
) {
    companion object {
        /** The layout of WearRouter::FindLoops. */
        fun readAll(bytes: ByteArray): List<Loop> {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return List(buffer.int) {
                val points = buffer.latLons()
                Loop(
                    points = points,
                    names = List(points.size / 2) { buffer.text() },
                    meters = buffer.double,
                    ascent = buffer.double,
                    grade = buffer.int,
                    outline = buffer.latLons(),
                )
            }
        }
    }
}

/** How a round trip climbs (wearable::LoopClimb). */
internal enum class LoopClimb { ANY, FLATTER, HILLY }

/** What ways a round trip has more of (wearable::LoopSurface). */
internal enum class LoopSurface { ANY, TRAILS, PAVED }

/** What round trip to look for (wearable::LoopRequest). */
internal data class LoopRequest(
    val type: RouteType,
    val lat: Double,
    val lon: Double,
    val meters: Double,
    val climb: LoopClimb = LoopClimb.ANY,
    val surface: LoopSurface = LoopSurface.ANY,
    /** An eighth of the compass from the north clockwise, negative for any direction. */
    val side: Int = -1,
    /** The points chosen: the start at [lat] and [lon], null for the user, and what it goes towards. */
    val ends: LoopEnds = LoopEnds(),
)

/** The points chosen for a round trip to look for: its start, null for the user, and what it goes towards. */
internal data class LoopEnds(val start: Navigator.Point? = null, val towards: Navigator.Point? = null)
