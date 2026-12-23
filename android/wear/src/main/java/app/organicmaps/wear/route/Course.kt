package app.organicmaps.wear.route

/** What a route goes by: the roads between its points, a trail of the map data, or a track. */
internal sealed interface Course {
    data object Roads : Course

    data class OfTrail(
        val trail: Trail,
        /** The tapped point of it, latitude and longitude. */
        val entry: Pair<Double, Double>?,
        val isReversed: Boolean = false,
        /** From its start, even when its nearest point is much closer (run G3). */
        val fromStart: Boolean = false,
    ) : Course

    /**
     * Latitude and longitude pairs in the direction to go; without an approach, entered straight from the user at
     * its first point (a recovered navigation's line, C0-1); [fromStart]: from its first point, even when its
     * nearest point is much closer (run G3).
     */
    class OfTrack(val latLons: FloatArray, val hasApproach: Boolean = true, val fromStart: Boolean = false) : Course

    /** Back along the walked track, always from its first point. */
    class OfWayBack(val back: WayBack) : Course
}

/** Latitude and longitude pairs the other way. */
internal fun reversed(latLons: FloatArray) =
    FloatArray(latLons.size) { i -> latLons[latLons.size - 2 - i / 2 * 2 + i % 2] }
