package app.organicmaps.wear.route

import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouteEndsNative
import app.organicmaps.wear.ui.coordinatesText

/**
 * The ends of a planned route of points are chosen from its overview, or only its start while the finish is to come
 * (docs/WEARABLES_FEATURES.md, "The ends of a planned route").
 */
internal val Navigator.canChooseEnds: Boolean
    get() = canAddStop || (phase == Navigator.Phase.IDLE && startPoint != null && waitingDestination == null)

/** What the user's place is called while a route is planned with it. */
private val Navigator.myPlaceName: String get() = app.getString(R.string.p2p_your_location)

/** Where the user is now. */
internal val Navigator.myPlace: Navigator.Point?
    get() = model.myPosition()?.let { (lat, lon) -> Navigator.Point(myPlaceName, lat, lon) }

internal val Navigator.routePoints: RoutePoints
    get() = RoutePoints(startPoint, stops, destination?.let { it.at(it.asked ?: (it.lat to it.lon)) })

private fun Navigator.Point.at(place: Pair<Double, Double>) = copy(lat = place.first, lon = place.second)

/** Built, the route ends at the end of the [line], on the road. */
internal fun Navigator.Point.endingOn(line: FloatArray) = at(line[line.size - 2].toDouble() to line.last().toDouble())
    .copy(asked = asked ?: (lat to lon))

/** Once. */
internal fun Navigator.takePointsLeft(): RoutePoints? = pointsLeft.also { pointsLeft = null }

internal fun Navigator.endRows(end: RouteEnd, canLocate: Boolean): List<EndRow> =
    routePoints.rows(end, myPlace, canLocate)

/** The core's rule (wearable::SetRouteEnd); [picked] is the place chosen on the map, found or of the marks. */
internal fun Navigator.setEnd(end: RouteEnd, choice: EndChoice, picked: Navigator.Point? = null) {
    wantedEnd = null
    if (canChooseEnds) plan(routePoints.setting(end, choice, picked, myPlace))
}

internal fun Navigator.plan(points: RoutePoints) {
    startPoint = points.start
    val finish = points.finish
    if (finish != null) plan(finish, points.stops) else onPointsChanged?.invoke()
}

/**
 * The other end of the way to the next place chosen: the finish while a destination is added, where a new start leads
 * to, else the start chosen or the user; null while it is not known.
 */
internal val Navigator.wayFrom: Pair<Double, Double>?
    get() =
        when (wantedEnd) {
            RouteEnd.NEXT -> destination?.let { it.lat to it.lon }
            RouteEnd.START -> (stops.firstOrNull() ?: destination)?.let { it.lat to it.lon }
            RouteEnd.FINISH, null -> planningStart
        }

/** The end of the route to choose while the other is chosen, or the one opened in the overview. */
internal val Navigator.wantedPoint: Navigator.PointKind?
    get() {
        val isIdle = phase == Navigator.Phase.IDLE
        return when {
            waitingDestination != null -> Navigator.PointKind.START
            wantedEnd == RouteEnd.START && canChooseEnds -> Navigator.PointKind.START
            wantedEnd != null && canChooseEnds -> Navigator.PointKind.FINISH
            startPoint != null && destination == null && isIdle -> Navigator.PointKind.FINISH
            else -> null
        }
    }

/** The guidance starts: the user leaves the place that was theirs, it is told as what it is of the route. */
internal fun Navigator.nameMyPlaces() {
    val start = model.lastLocation?.takeIf { startPoint == null }

    fun isAtStart(place: Navigator.Point) =
        start != null && RouteEndsNative.nativeIsSamePlace(start.latitude, start.longitude, place.lat, place.lon)

    fun named(place: Navigator.Point, other: () -> String) = when {
        place.name != myPlaceName -> place
        isAtStart(place) -> place.copy(name = app.getString(R.string.watch_start_point))
        else -> place.copy(name = other())
    }
    destination = destination?.let { named(it) { app.getString(R.string.watch_finish) } }
    stops = stops.map { stop -> named(stop) { coordinatesText(stop.lat, stop.lon) } }
}

/** One to remove: the user's place is none. */
internal fun Navigator.hasPoint(end: RouteEnd): Boolean = when (end) {
    RouteEnd.START -> startPoint != null
    RouteEnd.FINISH -> destination != null
    RouteEnd.NEXT -> false
}

internal fun Navigator.removePoint(end: RouteEnd) = when (end) {
    RouteEnd.START -> setStart(null)
    RouteEnd.FINISH -> removeFinish()
    RouteEnd.NEXT -> Unit
}
