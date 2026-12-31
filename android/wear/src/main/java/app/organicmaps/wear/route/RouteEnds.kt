package app.organicmaps.wear.route

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouteEndsNative
import app.organicmaps.wear.ui.coordinatesText
import app.organicmaps.wear.ui.isCoordinatesText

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

/**
 * To be kept among the tracks for another day: a route by its points, a round trip too. A track and a trail are there
 * already, the ruler only measures.
 */
internal val Navigator.canBeSaved: Boolean get() = canAddStop && type.isNavigable

/**
 * As the phone's (BookmarkManager::GenerateSavedRouteName): "from - to" without an end that has no name of its own, the
 * user's place or bare coordinates; empty without both. A round trip by its title.
 */
internal val Navigator.nameToSave: String
    get() = routePoints.let { listOfNotNull(it.start.takeIf { loop == null }, it.finish) }
        .map(::ownName)
        .filter(String::isNotEmpty)
        .joinToString(" - ")

/** Empty for one without a name of its own. */
internal val Navigator.finishName: String get() = destination?.let(::ownName).orEmpty()

// Bare coordinates by their look: built, the finish stands on the road, some meters off the place they are of.
private fun Navigator.ownName(point: Navigator.Point): String =
    point.name.takeUnless { it == myPlaceName || isCoordinatesText(it) }.orEmpty()

private fun Navigator.Point.at(place: Pair<Double, Double>) = copy(lat = place.first, lon = place.second)

/** Built, the route ends at the end of the [line], on the road. */
internal fun Navigator.Point.endingOn(line: FloatArray) = at(line[line.size - 2].toDouble() to line.last().toDouble())
    .copy(asked = asked ?: (lat to lon))

/** "Route from": the place becomes the start; the finish waiting for it is built to. */
internal fun Navigator.routeFrom(name: String, lat: Double, lon: Double) = setStart(Navigator.Point(name, lat, lon))

internal val Navigator.canAddStop: Boolean
    get() = phase == Navigator.Phase.PREVIEW && destination != null && !isFollowingTrack

/** No more points are asked for: the route stays as it is, half of one goes. */
internal fun Navigator.stopAsking() {
    if (wantedEnd != null) wantedEnd = null else cancel()
}

/** Once. */
internal fun Navigator.takePointsLeft(): RoutePoints? = pointsLeft.also { pointsLeft = null }

/** The end the next place chosen is for, and those of the round trip to look for. */
internal class WantedEnds {
    var wanted by mutableStateOf<RouteEnd?>(null)
    var ofLoop by mutableStateOf(LoopEnds())
}

/** Of the route's overview or of a round trip to look for: the next place chosen is this end. */
internal var Navigator.wantedEnd: RouteEnd?
    get() = wantedEnds.wanted
    set(end) {
        wantedEnds.wanted = end
    }

internal var Navigator.loopEnds: LoopEnds
    get() = wantedEnds.ofLoop
    set(ends) {
        wantedEnds.ofLoop = ends
    }

/** The place shown can be taken for the end wanted: a round trip is looked for beside any planned route. */
internal val Navigator.canTakeWantedEnd: Boolean
    get() = if (wantedEnd?.isOfLoop == true) canChangeRoute else canChooseEnds

internal fun Navigator.endRows(end: RouteEnd, canLocate: Boolean): List<EndRow> {
    val points = if (end.isOfLoop) RoutePoints(loopEnds.start, emptyList(), null) else routePoints
    return points.rows(end, myPlace, canLocate)
}

/** The core's rule (wearable::SetRouteEnd); [picked] is the place chosen on the map, found or of the marks. */
internal fun Navigator.setEnd(end: RouteEnd, choice: EndChoice, picked: Navigator.Point? = null) {
    wantedEnd = null
    when (end) {
        RouteEnd.LOOP_START -> loopEnds = loopEnds.copy(start = picked)
        RouteEnd.LOOP_TOWARDS -> loopEnds = loopEnds.copy(towards = picked)
        else -> if (canChooseEnds) plan(routePoints.setting(end, choice, picked, myPlace))
    }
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
            RouteEnd.LOOP_TOWARDS -> loopEnds.start?.let { it.lat to it.lon } ?: planningStart
            RouteEnd.FINISH, RouteEnd.LOOP_START, null -> planningStart
        }

/** The end of the route to choose while the other is chosen, or the one opened in the overview. */
internal val Navigator.wantedPoint: Navigator.PointKind?
    get() {
        val isIdle = phase == Navigator.Phase.IDLE
        val wanted = wantedEnd
        return when {
            wanted?.isOfLoop == true && canTakeWantedEnd ->
                if (wanted == RouteEnd.LOOP_START) Navigator.PointKind.START else Navigator.PointKind.FINISH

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
    else -> false
}

internal fun Navigator.removePoint(end: RouteEnd) = when (end) {
    RouteEnd.START -> setStart(null)
    RouteEnd.FINISH -> removeFinish()
    else -> Unit
}
