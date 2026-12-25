package app.organicmaps.wear.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.map.DirectionTarget
import app.organicmaps.wear.map.MapDirection
import app.organicmaps.wear.route.Navigator

/**
 * The direction to a point as the screens show it, as in AppModel on watchOS: set by a place's card, cleared by the
 * menus or a started route, away while one is planned. Main thread.
 */
internal class DirectionState(private val point: DirectionTarget, private val host: Host) {
    interface Host {
        /** Latitude and longitude, null while not known. */
        val position: Pair<Double, Double>?

        /** On the map; null for none. */
        fun draw(direction: MapDirection?)

        /** One tap on the wrist: the point is reached. */
        fun tapReached()

        fun post(action: Runnable, delayMs: Long)

        fun cancel(action: Runnable)
    }

    var isSet by mutableStateOf(point.target != null)
        private set

    /** The point is reached, for a few seconds. */
    var isReached by mutableStateOf(false)
        private set

    /** On the map now. */
    var drawn by mutableStateOf<MapDirection?>(null)
        private set
    private var isHidden = false
    private val endReached = Runnable { isReached = false }

    fun show(lat: Double, lon: Double, name: String) {
        forgetReached()
        point.set(lat, lon, name)
        isSet = true
        update()
    }

    fun clear() {
        if (!isSet) return
        forgetReached()
        point.clear()
        isSet = false
        update()
    }

    /** A planned route's marks are alone on the map, the direction is back if it is not started. */
    fun routeChanged(phase: Navigator.Phase) {
        isHidden = phase != Navigator.Phase.IDLE
        if (phase == Navigator.Phase.NAVIGATING) clear()
        update()
    }

    fun onPosition(lat: Double, lon: Double) {
        if (!isSet) return
        if (point.isReached(lat, lon)) {
            host.tapReached()
            isReached = true
            host.cancel(endReached)
            host.post(endReached, REACHED_MS)
        }
        update()
    }

    /** The units may have changed. */
    fun update() {
        val target = point.target.takeUnless { isHidden }
        val next =
            target?.let { (lat, lon) ->
                val distance = host.position?.let { point.distance(it.first, it.second) }
                MapDirection(lat, lon, point.name, distance.orEmpty())
            }
        if (next == drawn) return
        drawn = next
        host.draw(next)
    }

    private fun forgetReached() {
        host.cancel(endReached)
        isReached = false
    }

    internal companion object {
        // AppModel.tellPointReached on watchOS.
        const val REACHED_MS = 6000L
    }
}
