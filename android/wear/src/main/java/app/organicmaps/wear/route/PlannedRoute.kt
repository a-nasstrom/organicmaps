package app.organicmaps.wear.route

import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.map.metersBetween
import java.util.UUID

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

/** A route is being built, on the way too: its card is on the map. */
internal val Navigator.isBuilding: Boolean get() = phase == Navigator.Phase.BUILDING || coming != null

/** Of the finish of the route being built or planned. */
internal val Navigator.askedName: String get() = (coming?.destination ?: destination)?.name.orEmpty()

/** The round trip planned, until its points change. */
internal val Navigator.loop: Loop? get() = (course as? Course.OfLoop)?.loop

/** A trail, a track or a round trip can go the other way. */
internal val Navigator.canReverse: Boolean
    get() = phase == Navigator.Phase.PREVIEW && (isFollowingTrack || isLoop)

// One found, though the roads end it a little off its start, or the finish where it starts, through stops.
private val Navigator.isLoop: Boolean
    get() {
        if (loop != null) return true
        val finish = destination ?: return false
        val start = planningStart ?: return false
        return stops.size > 1 && metersBetween(start.first, start.second, finish.lat, finish.lon) < SAME_START_M
    }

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

/** A round trip through its points back to the start: the user's position, or the point it was looked for from. */
internal fun Navigator.follow(loop: Loop, request: LoopRequest, name: String) {
    if (!canChangeRoute) return
    val user = model.myPosition()
    val isFromUser = user != null && metersBetween(user.first, user.second, request.lat, request.lon) < SAME_START_M
    startPoint = if (isFromUser) null else Navigator.Point(name, request.lat, request.lon)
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

/** The trail, the track or the round trip the other way. */
internal fun Navigator.reverse() {
    val finish = destination ?: return
    if (!canReverse) return
    when (val current = course) {
        is Course.OfTrail -> build(finish, emptyList(), current.copy(isReversed = !current.isReversed))

        is Course.OfTrack ->
            build(finish, emptyList(), Course.OfTrack(reversed(current.latLons), fromStart = current.fromStart))

        is Course.OfLoop, Course.Roads -> build(finish, stops.reversed(), current)

        // Started once built, never planned.
        is Course.OfWayBack -> Unit
    }
}

/** The chosen start and the finish change places, the stops reversed. */
internal fun Navigator.swapStartAndFinish() {
    val start = startPoint ?: return
    val finish = destination ?: return
    if (!canSwap) return
    startPoint = finish.copy(id = UUID.randomUUID())
    build(start.copy(id = UUID.randomUUID()), stops.reversed())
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
    if (phase != Navigator.Phase.IDLE) build(finish, stops, if (isFollowingTrack) course else Course.Roads)
}

/** The last stop becomes the finish; without stops the route goes. */
internal fun Navigator.removeFinish() {
    if (stops.isEmpty()) {
        cancel()
    } else {
        build(stops.last(), stops.dropLast(1))
    }
}

// A round trip starts and ends within this.
private const val SAME_START_M = 30.0
