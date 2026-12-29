package app.organicmaps.wear.route

import app.organicmaps.wear.core.WearMapNative

/**
 * The route planned, as it was asked for: the way again when another asked for in its place does not come. Its line and
 * numbers stay meanwhile.
 */
internal class PlannedRoute(
    val destination: Navigator.Point?,
    val stops: List<Navigator.Point>,
    val startPoint: Navigator.Point?,
    val course: Course,
    val type: RouteType,
    val missing: Missing,
) {
    /** The maps missing along it, and how it is built once they are there. */
    class Missing(private val maps: Navigator.MissingMaps?, val retryBuild: (() -> Unit)?) {
        /** Null when all of them are on the watch by now. */
        fun mapsWithout(countries: List<String>) =
            maps?.copy(ids = maps.ids - countries.toSet())?.takeIf { it.ids.isNotEmpty() }
    }
}

/** The trail, the track or the round trip the other way. */
internal fun Navigator.reverse() {
    val finish = destination ?: return
    if (!canReverse) return
    when (val current = course) {
        is Course.OfTrail -> build(finish, emptyList(), current.copy(isReversed = !current.isReversed))

        is Course.OfTrack ->
            build(finish, emptyList(), Course.OfTrack(reversed(current.latLons), fromStart = current.fromStart))

        Course.Roads -> build(finish, stops.reversed())

        // Started once built, never planned.
        is Course.OfWayBack -> Unit
    }
}

/** The trail or track entered at its start rather than at its nearest point. */
internal fun Navigator.followFromStart() {
    val finish = destination ?: return
    if (phase != Navigator.Phase.PREVIEW || !entersAtNearest) return
    when (val current = course) {
        is Course.OfTrail -> build(finish, emptyList(), current.copy(fromStart = true))
        is Course.OfTrack -> build(finish, emptyList(), Course.OfTrack(current.latLons, current.hasApproach, true))
        is Course.OfWayBack, Course.Roads -> Unit
    }
}

/** A stop earlier (-1) or later (+1) on the way. */
internal fun Navigator.moveStop(stop: Navigator.Point, offset: Int) {
    val finish = destination ?: return
    val index = stops.indexOfFirst { it.id == stop.id }
    val other = index + offset
    if (index < 0 || other !in stops.indices) return
    val moved = stops.toMutableList()
    moved[index] = moved[other].also { moved[other] = moved[index] }
    build(finish, moved)
}

/** The stop goes into the middle of the way, where it lengthens it least: the core's rule. */
internal fun Navigator.addStop(name: String, lat: Double, lon: Double) {
    val finish = destination ?: return
    if (!canAddStop) return
    val start = planningStart ?: return
    val way = listOf(start) + stops.map { it.lat to it.lon } + (finish.lat to finish.lon)
    val index = WearMapNative.nativeStopIndex(way.flatMap { it.toList() }.toDoubleArray(), lat, lon)
    build(finish, stops.toMutableList().apply { add(index, Navigator.Point(name, lat, lon)) })
}

/** The place becomes the finish, the old finish the last stop, as the phone's "Add destination". */
internal fun Navigator.appendDestination(name: String, lat: Double, lon: Double) {
    val finish = destination ?: return
    if (!canAppendDestination) return
    isAppending = false
    build(Navigator.Point(name, lat, lon), stops + finish)
}

internal fun Navigator.removeStop(stop: Navigator.Point) {
    val finish = destination?.takeIf { canRemoveStop } ?: return
    if (phase == Navigator.Phase.NAVIGATING && guide.leaveOut(stop)) return
    build(finish, stops.filter { it.id != stop.id })
}

internal fun Navigator.changeType(newType: RouteType) {
    if (newType == type) return
    keepType(newType)
    val finish = destination ?: return
    if (phase != Navigator.Phase.IDLE) build(finish, stops, course)
}

/** The last stop becomes the finish; without stops the route goes. */
internal fun Navigator.removeFinish() {
    if (stops.isEmpty()) {
        cancel()
    } else {
        build(stops.last(), stops.dropLast(1))
    }
}
