package app.organicmaps.wear.route

/** What a route goes by: the roads between its points, a trail of the map data, or a track. */
internal sealed interface Course {
    data object Roads : Course

    /** By the roads through the points of a round trip; with others it is a route of its own. */
    class OfLoop(val loop: Loop) : Course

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
     * nearest point is much closer (run G3). Not [isNamed], a line taken over from the phone or recovered: its name is
     * not that of the way. [isUnderWay]: its first point is where the user comes back to it, not its start.
     */
    class OfTrack(
        val latLons: FloatArray,
        val hasApproach: Boolean = true,
        val fromStart: Boolean = false,
        val isNamed: Boolean = true,
        val isUnderWay: Boolean = false,
    ) : Course

    /** Back along the walked track, always from its first point. */
    class OfWayBack(val back: WayBack) : Course
}

/** Latitude and longitude pairs the other way. */
internal fun reversed(latLons: FloatArray) =
    FloatArray(latLons.size) { i -> latLons[latLons.size - 2 - i / 2 * 2 + i % 2] }

/** A trail's or a track's name, for the map. */
internal fun Course.routeName(destination: Navigator.Point?): String = when (this) {
    is Course.OfTrail -> trail.name
    is Course.OfTrack -> destination?.name.orEmpty().takeIf { isNamed }.orEmpty()
    is Course.OfLoop, is Course.OfWayBack, Course.Roads -> ""
}
