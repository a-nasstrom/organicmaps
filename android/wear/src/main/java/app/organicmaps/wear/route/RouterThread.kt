package app.organicmaps.wear.route

import android.content.Context
import android.content.SharedPreferences
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.map.MapRenderer
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.Executors

/** The native router on its own thread, one work at a time; made with the first one, on the map's data. */
internal class RouterThread(
    context: Context,
    private val renderer: MapRenderer,
    private val prefs: SharedPreferences,
) {
    private val thread = Executors.newSingleThreadExecutor { Thread(it, "MapRouter") }
    private val main = Handler(Looper.getMainLooper())

    // With the wrist down the watch sleeps between positions: kept awake until the result is told.
    private val awake =
        context
            .getSystemService(PowerManager::class.java)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "app.organicmaps.wear:router")
            .apply { setReferenceCounted(false) }
    private var runningCount = 0

    // Made on the router's thread; cancelled from the main one.
    @Volatile
    private var router = 0L
    private var countriesSent: List<String>? = null

    // Set on the main thread by release(): no new work reads the map's data, no result is told.
    @Volatile
    private var isReleased = false

    // For the main thread: after release() the router may be being destroyed on its own thread.
    private val liveRouter: Long get() = if (isReleased) 0L else router

    /** The country maps on the watch to route over. */
    @Volatile
    var countries: List<String> = emptyList()

    /** The work on the router's thread, its result on the main one; null before the map is there. */
    fun <T> run(work: (router: Long) -> T, onResult: (T?) -> Unit) {
        ++runningCount
        awake.acquire(LONGEST_WORK_MS)
        thread.execute {
            val router = prepare()
            val result = if (router == 0L || isReleased) null else work(router)
            main.post {
                // Nothing is told to a session that is gone.
                if (!isReleased) onResult(result)
                if (--runningCount == 0 && awake.isHeld) awake.release()
            }
        }
    }

    fun onMain(action: () -> Unit) {
        main.post(action)
    }

    /** The running build ends at once. */
    fun cancel() {
        val router = liveRouter
        if (router != 0L) RouterNative.nativeCancel(router)
    }

    fun clear() = thread.execute { if (router != 0L) RouterNative.nativeClear(router) }

    /** Another route is built in place of the one planned, kept meanwhile (wearable::RouteAside). */
    fun putAside() = thread.execute { if (router != 0L) RouterNative.nativePutAside(router) }

    /** The other one is there: the kept one goes. */
    fun dropAside() = thread.execute { if (router != 0L) RouterNative.nativeDropAside(router) }

    /** It did not come: the kept one is followed again. */
    fun takeBack() = thread.execute { if (router != 0L) RouterNative.nativeTakeBack(router) }

    fun setVoiceLocale(locale: String) = run({ RouterNative.nativeSetVoiceLocale(it, locale) }) {}

    val recalculatingText: String
        get() = liveRouter.takeIf { it != 0L }?.let(RouterNative::nativeRecalculatingText).orEmpty()
    val arrivedText: String
        get() = liveRouter.takeIf { it != 0L }?.let(RouterNative::nativeArrivedText).orEmpty()

    /** The arrival with the rests now, the outing ([SessionNative.Outing]) set first; null without a router. */
    fun arrivalSeconds(outing: DoubleArray): Double? {
        val router = liveRouter
        if (router == 0L) return null
        return RouterNative.nativeArrivalSeconds(
            router,
            outing[SessionNative.Outing.ID].toLong(),
            outing[SessionNative.Outing.MOVING_SECONDS],
            outing[SessionNative.Outing.REST_SECONDS],
            outing[SessionNative.Outing.DONE_METERS],
        )
    }

    /** From the user to a place this far along the kept route: meters and seconds; null without a route. */
    fun wayTo(routeMeters: Double): Pair<Double, Double>? {
        val router = liveRouter
        if (router == 0L) return null
        val way = RouterNative.nativeWayTo(router, routeMeters)
        return if (way.isEmpty()) null else way[0] to way[1]
    }

    /** The surfaces and the ways an earlier workout went along; nothing off the roads. */
    fun compositionOf(way: WorkoutSummary, onResult: (Composition?) -> Unit) {
        if (!way.track.isShown) return
        run({ handle ->
            val bytes = RouterNative.nativeWayComposition(handle, way.track.latLons, way.track.starts)
            Composition.read(ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN))
        }, onResult)
    }

    /** The paces learned on foot and by bicycle are kept for the next start of the app. */
    fun savePaces() = thread.execute {
        if (router == 0L) return@execute
        prefs
            .edit()
            .putString(KEY_FOOT_PACE, RouterNative.nativePace(router, false))
            .putString(KEY_BICYCLE_PACE, RouterNative.nativePace(router, true))
            .apply()
    }

    /**
     * The running build is cancelled and the router destroyed after the works already queued; [onGone] runs on the
     * router's thread after that, so the map's data it reads can go then and not before. Returns at once.
     */
    fun release(onGone: () -> Unit) {
        cancel()
        isReleased = true
        thread.execute {
            if (router != 0L) RouterNative.nativeDestroy(router)
            router = 0L
            onGone()
        }
        thread.shutdown()
        if (awake.isHeld) awake.release()
    }

    private fun prepare(): Long {
        if (isReleased) return 0L
        if (router == 0L) {
            val map = renderer.mapHandle
            if (map == 0L) return 0L
            router = RouterNative.nativeCreate(map)
            RouterNative.nativeSetPaces(
                router,
                prefs.getString(KEY_FOOT_PACE, "")!!,
                prefs.getString(KEY_BICYCLE_PACE, "")!!,
            )
        }
        val maps = countries
        if (maps != countriesSent) {
            RouterNative.nativeSetCountries(router, maps.toTypedArray())
            countriesSent = maps
        }
        return router
    }

    private companion object {
        const val KEY_FOOT_PACE = "pace.foot"
        const val KEY_BICYCLE_PACE = "pace.bicycle"

        // Past the core's limit for a route.
        const val LONGEST_WORK_MS = 60_000L
    }
}

/**
 * On the router's thread, through the start, the stops and the finish; with a user, the approach from them;
 * [isGoingOn]: a stop skipped, the user goes on the way they go; [knownRoads] of a recovered route.
 */
@Suppress("LongParameterList")
internal fun buildRoute(
    router: Long,
    type: RouteType,
    points: List<Pair<Double, Double>>,
    user: Pair<Double, Double>?,
    isGoingOn: Boolean = false,
    knownRoads: String = "",
): RouteResult = RouteResult.entries[
    RouterNative.nativeBuild(
        router,
        type.code,
        DoubleArray(points.size) { points[it].first },
        DoubleArray(points.size) { points[it].second },
        user != null,
        user?.first ?: 0.0,
        user?.second ?: 0.0,
        isGoingOn,
        knownRoads,
    ),
]

/**
 * What a build of a route gave: its result, the route and the maps it lacks; whether the trail or track is entered at
 * its nearest point, its start being much farther (run G3).
 */
internal class BuildResult(
    val code: RouteResult,
    val route: RouteData?,
    val missing: List<String>,
    val entersAtNearest: Boolean = false,
)

/** A route by the roads through the points, on the router's thread. */
internal fun buildOnThread(
    router: Long,
    type: RouteType,
    points: List<Pair<Double, Double>>,
    user: Pair<Double, Double>?,
    knownRoads: String,
): BuildResult {
    val code = buildRoute(router, type, points, user, knownRoads = knownRoads)
    return when (code) {
        RouteResult.SUCCESS ->
            BuildResult(
                code,
                RouteData.of(router)?.apply { isApproachKnown = user != null },
                RouterNative.nativeMissingMapsAlongRoute(router).toList(),
            )

        RouteResult.NEED_MORE_MAPS ->
            BuildResult(
                code,
                null,
                RouterNative
                    .nativeMissingMaps(
                        router,
                        DoubleArray(points.size) { points[it].first },
                        DoubleArray(points.size) { points[it].second },
                    ).toList(),
            )

        else -> BuildResult(code, null, emptyList())
    }
}

/** A trail, a track or the way back followed from the user, on the router's thread. */
internal fun followOnThread(router: Long, type: RouteType, by: Course, user: Pair<Double, Double>): BuildResult {
    val code =
        when (by) {
            is Course.OfTrail ->
                RouterNative.nativeFollowTrail(
                    router,
                    type.code,
                    by.trail.map,
                    by.trail.relation,
                    user.first,
                    user.second,
                    by.entry != null,
                    by.entry?.first ?: 0.0,
                    by.entry?.second ?: 0.0,
                    by.isReversed,
                    by.fromStart,
                )

            is Course.OfTrack ->
                RouterNative.nativeFollowTrack(
                    router,
                    type.code,
                    by.latLons,
                    user.first,
                    user.second,
                    by.hasApproach,
                    by.fromStart,
                )

            is Course.OfWayBack ->
                RouterNative.nativeFollowWayBack(
                    router,
                    type.code,
                    by.back.line,
                    by.back.breaks,
                    user.first,
                    user.second,
                )

            Course.Roads, is Course.OfLoop -> RouteResult.ERROR.ordinal
        }
    return when (val result = RouteResult.entries[code]) {
        RouteResult.SUCCESS ->
            BuildResult(
                result,
                RouteData.of(router),
                RouterNative.nativeMissingMapsAlongRoute(router).toList(),
                RouterNative.nativeEntersAtNearest(router),
            )

        else -> BuildResult(result, null, emptyList())
    }
}
