package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.RouterNative

/** "To here" of a trail, a place on the map: where it leads, and that the user is there already. Main thread. */
internal class TrailGoal(private val router: RouterThread) {
    /** The trail's point nearest to where the way comes from; [isOnTrail]: the way comes from the trail itself. */
    data class Found(val lat: Double, val lon: Double, val isOnTrail: Boolean)

    /** Asked of a trail the way comes from: told for a few seconds. */
    var isToldOnTrail by mutableStateOf(false)
        private set

    var isLooking = false
        private set
    private var number = 0
    private val main = Handler(Looper.getMainLooper())
    private val endTold = Runnable { isToldOnTrail = false }

    /** Only the last one looked for is told; nothing when the trail cannot be read. */
    fun find(trail: Trail, from: Pair<Double, Double>, onFound: (Found) -> Unit) {
        val asked = ++number
        isLooking = true
        router.run({
            RouterNative.nativeTrailPoint(it, trail.map, trail.relation, from.first, from.second)
        }) { found ->
            if (asked != number) return@run
            isLooking = false
            if (found != null && found.isNotEmpty()) onFound(Found(found[0], found[1], found[2] != 0.0))
        }
    }

    /** The finish that waited for the start: a place as it is, of a trail its point; null when the start is on it. */
    fun findFinish(waiting: Navigator.Point, start: Pair<Double, Double>?, onFound: (Navigator.Point?) -> Unit) {
        val trail = waiting.trail
        if (trail == null || start == null) return onFound(waiting)
        find(trail, start) {
            onFound(if (it.isOnTrail) null else waiting.copy(lat = it.lat, lon = it.lon, trail = null))
        }
    }

    fun tellOnTrail() {
        isToldOnTrail = true
        main.removeCallbacks(endTold)
        main.postDelayed(endTold, TOLD_MS)
    }

    private companion object {
        // As "Point reached" and as on watchOS.
        const val TOLD_MS = 6000L
    }
}

/**
 * The trail's nearest point becomes the finish or the end wanted, as a place there, a new route by the trail's
 * way of travel. False when the way comes from the trail itself: that is told, the route stays.
 */
internal fun Navigator.routeTo(trail: Trail, goal: TrailGoal.Found): Boolean {
    if (!canChangeRoute) return false
    if (wayFrom != null && goal.isOnTrail) {
        trailGoal.tellOnTrail()
        return false
    }
    val end = wantedEnd
    if (end != null) {
        setEnd(end, EndChoice.ON_MAP, Navigator.Point(trail.name, goal.lat, goal.lon))
    } else {
        if (!canAddStop) keepType(trail.kind.routeType)
        routeTo(Navigator.Point(trail.name, goal.lat, goal.lon, trail = trail))
    }
    return true
}
