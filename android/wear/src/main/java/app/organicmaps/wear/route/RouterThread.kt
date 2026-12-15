package app.organicmaps.wear.route

import android.content.SharedPreferences
import android.os.Handler
import android.os.Looper
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.MapRenderer
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

/** The native router on its own thread, one work at a time; made with the first one, on the map's data. */
internal class RouterThread(private val renderer: MapRenderer, private val prefs: SharedPreferences) {
    private val thread = Executors.newSingleThreadExecutor { Thread(it, "MapRouter") }
    private val main = Handler(Looper.getMainLooper())

    // Made on the router's thread; cancelled from the main one.
    @Volatile
    private var router = 0L
    private var countriesSent: List<String>? = null

    /** The country maps on the watch to route over. */
    @Volatile
    var countries: List<String> = emptyList()

    /** The work on the router's thread, its result on the main one; null before the map is there. */
    fun <T> run(work: (router: Long) -> T, onResult: (T?) -> Unit) {
        thread.execute {
            val router = prepare()
            val result = if (router == 0L) null else work(router)
            main.post { onResult(result) }
        }
    }

    /** The running build ends at once. */
    fun cancel() {
        if (router != 0L) RouterNative.nativeCancel(router)
    }

    fun clear() = thread.execute { if (router != 0L) RouterNative.nativeClear(router) }

    /** The paces learned on foot and by bicycle are kept for the next start of the app. */
    fun savePaces() = thread.execute {
        if (router == 0L) return@execute
        prefs
            .edit()
            .putString(KEY_FOOT_PACE, RouterNative.nativePace(router, false))
            .putString(KEY_BICYCLE_PACE, RouterNative.nativePace(router, true))
            .apply()
    }

    fun release() {
        thread.execute {
            if (router != 0L) RouterNative.nativeDestroy(router)
            router = 0L
        }
        thread.shutdown()
        thread.awaitTermination(RELEASE_WAIT_S, TimeUnit.SECONDS)
    }

    private fun prepare(): Long {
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
        const val RELEASE_WAIT_S = 2L
    }
}

/** On the router's thread, through the start, the stops and the finish; with a user, the approach from them. */
internal fun buildRoute(
    router: Long,
    type: RouteType,
    points: List<Pair<Double, Double>>,
    user: Pair<Double, Double>?,
): RouteResult = RouteResult.entries[
    RouterNative.nativeBuild(
        router,
        type.ordinal,
        DoubleArray(points.size) { points[it].first },
        DoubleArray(points.size) { points[it].second },
        user != null,
        user?.first ?: 0.0,
        user?.second ?: 0.0,
    ),
]
