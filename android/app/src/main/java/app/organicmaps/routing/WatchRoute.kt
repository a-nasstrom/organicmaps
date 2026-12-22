package app.organicmaps.routing

import app.organicmaps.sdk.Framework
import app.organicmaps.sdk.routing.RoutingController
import app.organicmaps.sdk.wear.WearBridge
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import app.organicmaps.wear.protocol.isForWatch
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot

/**
 * The route the phone plans or follows, for the watch's map, as the iPhone's WatchService does: its line simplified
 * to a meter, given to the bridge when it is built or gone; the watch gets it once the user sends it. A no-op in the
 * variants without the link to the watch. Main thread.
 */
internal object WatchRoute {
    // The iPhone simplifies the line for the Apple Watch alike (MWMWatchDataSource).
    private const val SIMPLIFICATION_METERS = 1.0
    private const val METERS_PER_DEGREE = 111_320.0

    // Junctions only, never points between them.
    private const val NO_SPLITTING_METERS = 1e9

    /** "Send to watch" is offered: a watch to send to, and a route on foot or by bicycle (the watches take no other). */
    fun canSend(): Boolean = WearBridge.canSendToWatch && router(RoutingController.get()).isForWatch

    fun publish() {
        val routing = RoutingController.get()
        val isShown = routing.isBuilt && (routing.isPlanning || routing.isNavigating)
        WearBridge.publishRoute(if (isShown) route(routing) else null, routing.isPlanning || routing.isNavigating)
    }

    private fun route(routing: RoutingController): WearRoute? {
        val junctions = Framework.nativeGetRouteJunctionPoints(NO_SPLITTING_METERS) ?: return null
        if (junctions.size < 2) return null
        val lats = DoubleArray(junctions.size) { junctions[it].mLat }
        val lons = DoubleArray(junctions.size) { junctions[it].mLon }
        val kept = simplified(lats, lons)
        val latLons = FloatArray(kept.size * 2)
        kept.forEachIndexed { i, index ->
            latLons[i * 2] = lats[index].toFloat()
            latLons[i * 2 + 1] = lons[index].toFloat()
        }
        return WearRoute(latLons, router(routing), destination(routing))
    }

    // Its name as the route's panel shows it; none for a point that has none, nor for the user's own position.
    private fun destination(routing: RoutingController): String? =
        routing.endPoint?.takeUnless { it.isMyPosition }?.title?.takeIf { it.isNotBlank() }

    private fun router(routing: RoutingController) = WearRouter.entries[routing.lastRouterType.ordinal]

    // Douglas-Peucker on a local flat projection: the indices of the points kept.
    internal fun simplified(lats: DoubleArray, lons: DoubleArray): List<Int> {
        val kept = BooleanArray(lats.size)
        kept[0] = true
        kept[lats.size - 1] = true
        val cosLat = cos(Math.toRadians(lats[0]))
        fun x(i: Int) = lons[i] * cosLat * METERS_PER_DEGREE
        fun y(i: Int) = lats[i] * METERS_PER_DEGREE
        val ranges = ArrayDeque<Pair<Int, Int>>().apply { add(0 to lats.size - 1) }
        while (ranges.isNotEmpty()) {
            val (from, to) = ranges.removeLast()
            val dx = x(to) - x(from)
            val dy = y(to) - y(from)
            val length = hypot(dx, dy)
            var farthest = -1
            var farthestMeters = SIMPLIFICATION_METERS
            for (i in from + 1 until to) {
                val meters =
                    if (length == 0.0) {
                        hypot(x(i) - x(from), y(i) - y(from))
                    } else {
                        abs(dy * (x(i) - x(from)) - dx * (y(i) - y(from))) / length
                    }
                if (meters > farthestMeters) {
                    farthest = i
                    farthestMeters = meters
                }
            }
            if (farthest >= 0) {
                kept[farthest] = true
                ranges.add(from to farthest)
                ranges.add(farthest to to)
            }
        }
        return kept.indices.filter { kept[it] }
    }
}
