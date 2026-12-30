package app.organicmaps.wear.route

import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.metersBetween
import app.organicmaps.wear.ui.named

/**
 * A route as it was asked for: the one planned, the way again when another asked for in its place does not come, its
 * line and numbers staying meanwhile; or the one that comes in place of the route followed (Navigator.coming).
 */
internal class PlannedRoute(
    val destination: Navigator.Point?,
    val stops: List<Navigator.Point>,
    val startPoint: Navigator.Point?,
    val course: Course,
    val type: RouteType,
    val missing: Missing = Missing(null, null),
) {
    /** The maps missing along it, and how it is built once they are there. */
    class Missing(private val maps: Navigator.MissingMaps?, val retryBuild: (() -> Unit)?) {
        /** Null when all of them are on the watch by now. */
        fun mapsWithout(countries: List<String>) =
            maps?.copy(ids = maps.ids - countries.toSet())?.takeIf { it.ids.isNotEmpty() }
    }
}

/** The one planned now. */
internal fun Navigator.planned(retryBuild: (() -> Unit)?) =
    PlannedRoute(destination, stops, startPoint, course, type, PlannedRoute.Missing(missingMaps, retryBuild))

/** A route is being built, on the way too: its card is on the map. */
internal val Navigator.isBuilding: Boolean get() = phase == Navigator.Phase.BUILDING || coming != null

/** Of the finish of the route being built or planned. */
internal val Navigator.askedName: String get() = (coming?.destination ?: destination)?.name.orEmpty()

/** The round trip planned, until its points change. */
internal val Navigator.loop: Loop? get() = (course as? Course.OfLoop)?.loop

/** A trail, a track or a round trip can go the other way, and a route of points that changes by it. */
internal val Navigator.canReverse: Boolean
    get() = phase == Navigator.Phase.PREVIEW && (isFollowingTrack || loop != null || pointsReversed != null)

// By the core's rule (wearable::GetReversed): as the phone's swap of the start and the finish, from the user its points
// in reverse.
private val Navigator.pointsReversed: RoutePoints? get() = routePoints.reversed(myPlace)

/** Guidance along a trail, from the tapped point of it or from its end nearer to the user. */
internal fun Navigator.follow(
    trail: Trail,
    type: RouteType,
    entry: Pair<Double, Double>?,
    isReversed: Boolean = false,
) {
    if (!canChangeRoute) return
    startPoint = null
    keepType(type)
    // The finish is known once the route is built.
    build(Navigator.Point(trail.name, 0.0, 0.0), emptyList(), Course.OfTrail(trail, entry, isReversed), isNewWay = true)
}

/**
 * A round trip through its points back to the start: the user's position, or the point it was looked for from, the way
 * there being the approach.
 */
internal fun Navigator.follow(loop: Loop, request: LoopRequest, name: String) {
    if (!canChangeRoute) return
    val user = model.myPosition()
    val start = request.ends.start
    val isFromUser =
        start == null && user != null &&
            metersBetween(user.first, user.second, request.lat, request.lon) < SAME_START_M
    startPoint = if (isFromUser) null else start?.named() ?: Navigator.Point(name, request.lat, request.lon)
    keepType(request.type)
    val via =
        loop.names.mapIndexed { i, pointName ->
            Navigator.Point(pointName, loop.points[i * 2].toDouble(), loop.points[i * 2 + 1].toDouble())
        }
    build(Navigator.Point(name, request.lat, request.lon), via, Course.OfLoop(loop), isNewWay = true)
}

/** Along the way of an earlier workout, from its end nearer to the user. */
internal fun Navigator.follow(way: WorkoutSummary, name: String) {
    if (way.track.isShown) follow(way.track.latLons, way.followedType, name)
}

/** Along a line of latitude and longitude pairs, a track, from its end nearer to the user. */
internal fun Navigator.follow(line: FloatArray, type: RouteType, name: String) {
    val user = model.myPosition()
    if (!canChangeRoute || line.size < 4) return

    fun metersTo(i: Int) =
        user?.let { metersBetween(it.first, it.second, line[i].toDouble(), line[i + 1].toDouble()) } ?: 0.0
    startPoint = null
    keepType(type)
    val isReversed = metersTo(line.size - 2) < metersTo(0)
    build(Navigator.Point(name, 0.0, 0.0), emptyList(), Course.OfTrack(if (isReversed) reversed(line) else line), true)
}

/** The trail, the track, the round trip or the points the other way. */
internal fun Navigator.reverse() {
    val finish = destination ?: return
    if (!canReverse) return
    when (val current = course) {
        is Course.OfTrail -> build(finish, emptyList(), current.copy(isReversed = !current.isReversed))

        is Course.OfTrack ->
            build(finish, emptyList(), Course.OfTrack(reversed(current.latLons), fromStart = current.fromStart))

        is Course.OfLoop -> build(finish, stops.reversed(), current)

        Course.Roads -> pointsReversed?.let(::plan)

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
        is Course.OfLoop, is Course.OfWayBack, Course.Roads -> Unit
    }
}

/** The first stop does not go earlier nor the last one later. */
internal fun Navigator.canMoveStop(stop: Navigator.Point, offset: Int): Boolean {
    val index = stops.indexOfFirst { it.id == stop.id }
    return index >= 0 && index + offset in stops.indices
}

/** A stop earlier (-1) or later (+1) on the way. */
internal fun Navigator.moveStop(stop: Navigator.Point, offset: Int) {
    val finish = destination ?: return
    if (!canMoveStop(stop, offset)) return
    val index = stops.indexOfFirst { it.id == stop.id }
    val other = index + offset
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

internal fun Navigator.removeStop(stop: Navigator.Point) {
    val finish = destination?.takeIf { canRemoveStop } ?: return
    if (phase == Navigator.Phase.NAVIGATING && guide.leaveOut(stop)) return
    build(finish, stops.filter { it.id != stop.id })
}

internal fun Navigator.changeType(newType: RouteType) {
    if (newType == type) return
    keepType(newType)
    val finish = destination ?: return
    if (phase != Navigator.Phase.IDLE) build(finish, stops, if (isFollowingTrack) course else Course.Roads)
}

/** The last stop becomes the finish; without stops the route goes, a chosen start waits for another finish. */
internal fun Navigator.removeFinish() {
    if (stops.isNotEmpty()) return build(stops.last(), stops.dropLast(1))
    val start = startPoint
    cancel()
    pointsLeft = RoutePoints(start, emptyList(), null)
    start?.let(::setStart)
}

// A round trip starts and ends within this.
private const val SAME_START_M = 30.0
