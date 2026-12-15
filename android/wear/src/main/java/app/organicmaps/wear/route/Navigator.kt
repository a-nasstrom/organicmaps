package app.organicmaps.wear.route

import android.content.Context
import android.location.Location
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.R
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import java.util.UUID
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

/**
 * Plans routes on the watch, as Navigator.swift does before the start: to a place from the user or from a chosen
 * start, through stops, by a way of travel, with the approach to a chosen start; the built route on the map, fitted
 * to the screen, and what the overview tells. Builds run on the router's thread, one at a time; a new one cancels the
 * one before, whose result is dropped. Guidance comes with W3.3. Main thread.
 */
@Suppress("TooManyFunctions")
internal class Navigator(context: Context, private val renderer: MapRenderer, private val model: MapModel) {
    enum class Phase { IDLE, BUILDING, PREVIEW }

    /** A point of the route with its name: the finish, a stop or a chosen start. */
    data class Point(val name: String, val lat: Double, val lon: Double, val id: UUID = UUID.randomUUID())

    /** The maps a route needs that are not on the watch: blocking it, or only along a route built without them. */
    data class MissingMaps(val ids: List<String>, val blocksRoute: Boolean)

    /** Arriving after the sunset or in the dark, and when the sun sets there. */
    data class Daylight(val isDark: Boolean, val sunsetMillis: Long)

    enum class PointKind { START, STOP, FINISH }

    private val prefs = context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
    private val thread = Executors.newSingleThreadExecutor { Thread(it, "MapRouter") }
    private val main = Handler(Looper.getMainLooper())

    // Made on the router's thread; cancelled from the main one.
    @Volatile
    private var router = 0L
    private var countries: List<String> = emptyList()
    private var countriesSent: List<String>? = null

    // Tells the latest build's result from an earlier one's.
    private var buildNumber = 0
    private var retryBuild: (() -> Unit)? = null

    var phase by mutableStateOf(Phase.IDLE)
        private set

    /** The way of travel of the next route, the last one used. */
    var type by mutableStateOf(RouteType.entries.getOrElse(prefs.getInt(KEY_TYPE, 0)) { RouteType.PEDESTRIAN })
        private set

    var destination by mutableStateOf<Point?>(null)
        private set
    var stops by mutableStateOf<List<Point>>(emptyList())
        private set

    /** The route's start when chosen ("Route from"); the user's position otherwise. */
    var startPoint by mutableStateOf<Point?>(null)
        private set

    /** A finish chosen while no start is known: the route is built once there is one. */
    var waitingDestination by mutableStateOf<Point?>(null)
        private set

    var route by mutableStateOf<RouteData?>(null)
        private set
    var missingMaps by mutableStateOf<MissingMaps?>(null)
        private set
    var daylight by mutableStateOf<Daylight?>(null)
        private set

    /** The message of a build that failed, a string resource. */
    var errorMessage by mutableStateOf<Int?>(null)

    /** Places chosen now become the next destination after the finish (the overview's "Add destination"). */
    var isAppending by mutableStateOf(false)

    /** The marks of the route's points and the route changed: the map's marks follow. */
    var onPointsChanged: (() -> Unit)? = null

    /** The end of the route to choose while the other is chosen, or the next destination while they are added. */
    val wantedPoint: PointKind?
        get() =
            when {
                waitingDestination != null -> PointKind.START
                isAppending && canAppendDestination -> PointKind.FINISH
                startPoint != null && destination == null && phase == Phase.IDLE -> PointKind.FINISH
                else -> null
            }

    val canAddStop: Boolean get() = phase == Phase.PREVIEW && destination != null
    val canAppendDestination: Boolean get() = canAddStop
    val canSwap: Boolean get() = startPoint != null && destination != null && phase == Phase.PREVIEW

    /** A start chosen by the user, or the user's position. */
    private val planningStart: Pair<Double, Double>?
        get() = startPoint?.let { it.lat to it.lon } ?: model.myPosition()

    /** The maps on the watch changed: the router routes over them; a route that waited for them is built. */
    fun mapsChanged(countryMaps: List<String>) {
        countries = countryMaps
        val missing = missingMaps ?: return
        val left = missing.ids.filterNot { it in countryMaps }
        missingMaps = if (left.isEmpty()) null else missing.copy(ids = left)
        if (left.isEmpty() && (if (missing.blocksRoute) phase == Phase.IDLE else phase == Phase.PREVIEW)) {
            retryBuild?.invoke()
        }
    }

    /** "Route to": the place becomes the finish; stops stay while they can be added. */
    fun routeTo(name: String, lat: Double, lon: Double) {
        val finish = Point(name, lat, lon)
        if (planningStart == null) {
            waitingDestination = finish
            onPointsChanged?.invoke()
            return
        }
        build(finish, if (canAddStop) stops else emptyList())
    }

    /** "Route from": the place becomes the start; the finish waiting for it is built to. */
    fun routeFrom(name: String, lat: Double, lon: Double) = setStart(Point(name, lat, lon))

    /** A chosen start, or null for the user's position again. */
    fun setStart(point: Point?) {
        startPoint = point
        val waiting = waitingDestination
        val current = destination
        when {
            current == null && waiting != null -> {
                waitingDestination = null
                build(waiting, emptyList())
            }

            current != null && phase != Phase.IDLE -> build(current, stops)

            else -> onPointsChanged?.invoke()
        }
    }

    /** A stop before the finish. */
    fun addStop(name: String, lat: Double, lon: Double) {
        val finish = destination ?: return
        if (!canAddStop) return
        build(finish, stops + Point(name, lat, lon))
    }

    /** The place becomes the finish, the old finish the last stop, as the phone's "Add destination". */
    fun appendDestination(name: String, lat: Double, lon: Double) {
        val finish = destination ?: return
        if (!canAppendDestination) return
        isAppending = false
        build(Point(name, lat, lon), stops + finish)
    }

    fun removeStop(stop: Point) {
        val finish = destination ?: return
        build(finish, stops.filter { it.id != stop.id })
    }

    /** A stop earlier (-1) or later (+1) on the way. */
    fun moveStop(stop: Point, offset: Int) {
        val finish = destination ?: return
        val index = stops.indexOfFirst { it.id == stop.id }
        val other = index + offset
        if (index < 0 || other !in stops.indices) return
        val moved = stops.toMutableList()
        moved[index] = moved[other].also { moved[other] = moved[index] }
        build(finish, moved)
    }

    /** The last stop becomes the finish; without stops the route goes. */
    fun removeFinish() {
        if (stops.isEmpty()) {
            cancel()
        } else {
            build(stops.last(), stops.dropLast(1))
        }
    }

    fun changeType(newType: RouteType) {
        if (newType == type) return
        type = newType
        prefs.edit().putInt(KEY_TYPE, newType.ordinal).apply()
        val finish = destination ?: return
        if (phase != Phase.IDLE) build(finish, stops)
    }

    /** The chosen start and the finish change places, the stops reversed. */
    fun swapStartAndFinish() {
        val start = startPoint ?: return
        val finish = destination ?: return
        if (!canSwap) return
        startPoint = finish.copy(id = UUID.randomUUID())
        build(start.copy(id = UUID.randomUUID()), stops.reversed())
    }

    fun cancel() {
        dropRoute()
        missingMaps = null
        startPoint = null
        waitingDestination = null
        isAppending = false
        retryBuild = null
        onPointsChanged?.invoke()
    }

    /** No more points are asked for: the added ones stay, half a route goes. */
    fun stopAsking() {
        if (isAppending) isAppending = false else cancel()
    }

    fun dismissMissingMaps() {
        missingMaps = null
    }

    /** The route's point nearest to a point of the map within the radius: to remove it, as the phone's marks. */
    fun routePoint(lat: Double, lon: Double, radiusMeters: Double): Pair<Point, PointKind>? {
        val candidates =
            buildList {
                stops.forEach { add(it to PointKind.STOP) }
                startPoint?.let { add(it to PointKind.START) }
                if (phase == Phase.PREVIEW) destination?.let { add(it to PointKind.FINISH) }
            }
        return candidates
            .map { it to metersBetween(lat, lon, it.first.lat, it.first.lon) }
            .filter { it.second <= radiusMeters }
            .minByOrNull { it.second }
            ?.first
    }

    /** A stop's letter as the phone's route marks: B, C… after the start's A, then numbers. */
    fun letter(stopIndex: Int): String = STOP_LETTERS.getOrNull(stopIndex)?.toString() ?: (stopIndex + 2).toString()

    fun release() {
        dropRoute()
        thread.execute {
            if (router != 0L) RouterNative.nativeDestroy(router)
            router = 0L
        }
        thread.shutdown()
        thread.awaitTermination(RELEASE_WAIT_S, TimeUnit.SECONDS)
    }

    private fun build(finish: Point, via: List<Point>) {
        val start = planningStart
        if (start == null) {
            errorMessage = R.string.current_location_unknown_error_title
            return
        }
        retryBuild = { build(finish, via) }
        dropRoute()
        destination = finish
        stops = via
        phase = Phase.BUILDING
        onPointsChanged?.invoke()
        val number = ++buildNumber
        val buildType = type
        val points = listOf(start) + via.map { it.lat to it.lon } + (finish.lat to finish.lon)
        val user = if (startPoint != null) model.myPosition() else null
        val maps = countries
        thread.execute {
            val result = buildOnThread(buildType, points, user, maps)
            main.post { if (number == buildNumber && phase == Phase.BUILDING) didBuild(result) }
        }
    }

    private class BuildResult(val code: RouteResult, val route: RouteData?, val missing: List<String>)

    // On the router's thread.
    private fun buildOnThread(
        type: RouteType,
        points: List<Pair<Double, Double>>,
        user: Pair<Double, Double>?,
        maps: List<String>,
    ): BuildResult {
        if (router == 0L) {
            val map = renderer.mapHandle
            if (map == 0L) return BuildResult(RouteResult.ERROR, null, emptyList())
            router = RouterNative.nativeCreate(map)
        }
        if (maps != countriesSent) {
            RouterNative.nativeSetCountries(router, maps.toTypedArray())
            countriesSent = maps
        }
        RouterNative.nativeSetPaces(
            router,
            prefs.getString(KEY_FOOT_PACE, "")!!,
            prefs.getString(KEY_BICYCLE_PACE, "")!!,
        )
        val lats = DoubleArray(points.size) { points[it].first }
        val lons = DoubleArray(points.size) { points[it].second }
        val code =
            RouteResult.entries[
                RouterNative.nativeBuild(
                    router,
                    type.ordinal,
                    lats,
                    lons,
                    user != null,
                    user?.first ?: 0.0,
                    user?.second ?: 0.0,
                ),
            ]
        return when (code) {
            RouteResult.SUCCESS ->
                BuildResult(
                    code,
                    RouteData.read(RouterNative.nativeRouteData(router)),
                    RouterNative.nativeMissingMapsAlongRoute(router).toList(),
                )

            RouteResult.NEED_MORE_MAPS ->
                BuildResult(code, null, RouterNative.nativeMissingMaps(router, lats, lons).toList())

            else -> BuildResult(code, null, emptyList())
        }
    }

    private fun didBuild(result: BuildResult) {
        val data = result.route
        if (result.code != RouteResult.SUCCESS || data == null) {
            phase = Phase.IDLE
            destination = null
            if (result.code == RouteResult.NEED_MORE_MAPS && result.missing.isNotEmpty()) {
                missingMaps = MissingMaps(result.missing, blocksRoute = true)
            } else if (result.code != RouteResult.CANCELLED) {
                errorMessage = result.code.messageKey
            }
            onPointsChanged?.invoke()
            return
        }
        // The finish where the route ends, on the road.
        val line = data.line
        destination = destination?.copy(lat = line[line.size - 2].toDouble(), lon = line[line.size - 1].toDouble())
        route = data
        missingMaps = if (result.missing.isEmpty()) null else MissingMaps(result.missing, blocksRoute = false)
        phase = Phase.PREVIEW
        renderer.setRoute(data.line, data.approach.line)
        model.showAll(data.approach.line + data.line)
        checkDaylight(data)
        onPointsChanged?.invoke()
    }

    // As Navigator.checkDaylight: an arrival after the sunset or in the dark, at the user's pace.
    private fun checkDaylight(data: RouteData) {
        val finish = destination
        if (type == RouteType.RULER || finish == null) {
            daylight = null
            return
        }
        val now = System.currentTimeMillis()
        val arrival = now + ((data.timeSeconds + data.approach.timeSeconds) * MS_PER_S).toLong()
        val values = RouterNative.nativeArrivalLight(
            finish.lat,
            finish.lon,
            now / MS_PER_S_LONG,
            arrival / MS_PER_S_LONG,
        )
        daylight = if (values[0] == LIGHT_DAY) null else Daylight(values[0] == LIGHT_DARK, values[1] * MS_PER_S_LONG)
    }

    private fun dropRoute() {
        ++buildNumber
        if (router != 0L) RouterNative.nativeCancel(router)
        thread.execute { if (router != 0L) RouterNative.nativeClear(router) }
        if (route != null) renderer.setRoute(FloatArray(0), FloatArray(0))
        route = null
        daylight = null
        destination = null
        stops = emptyList()
        phase = Phase.IDLE
    }

    private fun metersBetween(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
        val result = FloatArray(1)
        Location.distanceBetween(lat1, lon1, lat2, lon2, result)
        return result[0].toDouble()
    }

    private companion object {
        const val PREFS = "route"
        const val KEY_TYPE = "type"
        const val KEY_FOOT_PACE = "pace.foot"
        const val KEY_BICYCLE_PACE = "pace.bicycle"
        const val STOP_LETTERS = "BCDEFGHIJKLMNOPQRSTUVWXYZ"
        const val MS_PER_S = 1000.0
        const val MS_PER_S_LONG = 1000L
        const val RELEASE_WAIT_S = 2L

        // wearable::daylight::Light.
        const val LIGHT_DAY = 0L
        const val LIGHT_DARK = 2L
    }
}
