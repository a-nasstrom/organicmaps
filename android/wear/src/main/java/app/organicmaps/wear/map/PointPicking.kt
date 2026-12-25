package app.organicmaps.wear.map

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.geometry.Offset
import app.organicmaps.wear.route.Navigator

/**
 * A point of the map being chosen: the mark stands in the middle of what is seen, the map moves under it ("Picking a
 * point" in docs/WEARABLES_FEATURES.md), as MapModel does on watchOS. What is under the mark is asked at the core's
 * rate, and once the map stands, it slides so that the mark is right on it. Main thread.
 */
internal class PointPicking(private val host: Host) {
    /** The map. */
    interface Host {
        /** Milliseconds of the uptime. */
        val now: Long

        /** The least time between two questions while the map moves. */
        val stepMs: Long

        /** By the finger or by itself. */
        val isMapMoving: Boolean

        fun post(action: Runnable, delayMs: Long)

        fun cancel(action: Runnable)

        /** What is under the mark now, one of these stops too; null while no map is drawn. Always answers, later. */
        fun ask(stops: List<Navigator.Point>, onPicked: (PickedPoint?) -> Unit)

        fun isUnderMark(point: PickedPoint): Boolean

        /** The map slides so that the mark is on the point, told on the wrist. */
        fun slideUnderMark(point: PickedPoint)

        /** Another thing under the mark: it is drawn anew. */
        fun pickedChanged()
    }

    /** The route's that may be taken out. Asked for each time: they are passed on the way. */
    var stops: () -> List<Navigator.Point> = { emptyList() }

    var isActive by mutableStateOf(false)
        private set

    /** Under the mark; null until the map answers first. */
    var picked by mutableStateOf<PickedPoint?>(null)
        private set

    /** The map followed the position before: it comes back there when nothing is chosen. */
    var returnsToPosition = false
        private set

    private val askNow = Runnable { ask { isAsking = false } }
    private val settleNow = Runnable { settle() }

    // Count up, so that the answers for an earlier choice are dropped, and those before the map's last move told apart.
    private var choices = 0
    private var moves = 0
    private var askedAt = 0L
    private var isAsking = false
    private var isSettling = false
    private var camera: Triple<Double, Double, Double>? = null

    fun start(returnsToPosition: Boolean) {
        end()
        this.returnsToPosition = returnsToPosition
        picked = null
        camera = null
        isActive = true
    }

    fun end() {
        ++choices
        isActive = false
        isAsking = false
        isSettling = false
        host.cancel(askNow)
        host.cancel(settleNow)
    }

    /** To be drawn there, x and y in pixels; null while no point is chosen. */
    fun mark(place: Offset): PickMark? =
        if (isActive) PickMark(place.x, place.y, hasTarget = picked?.hasTarget == true) else null

    /** Where the map is now: the latitude and the longitude under the mark, the zoom. */
    fun setCamera(lat: Double, lon: Double, zoom: Double) {
        val new = Triple(lat, lon, zoom)
        if (!isActive || new == camera) return
        camera = new
        moved()
    }

    /** The map moved, or the finger left it: the time it stands begins again. */
    fun moved() {
        if (!isActive) return
        ++moves
        askLater()
        settleLater()
    }

    /** The map's picture or the user's position changed: the map stands all the same. */
    fun refresh() {
        if (!isActive) return
        askLater()
        if (!isSettling) settleLater()
    }

    private fun askLater() {
        if (isAsking) return
        isAsking = true
        host.post(askNow, (askedAt + host.stepMs - host.now).coerceAtLeast(0))
    }

    private fun settleLater() {
        host.cancel(settleNow)
        isSettling = true
        host.post(settleNow, SETTLE_MS)
    }

    private fun settle() {
        if (host.isMapMoving) return settleLater()
        isSettling = false
        val movesBefore = moves
        ask { point ->
            val stands = moves == movesBefore
            if (point?.hasTarget == true && stands && !host.isUnderMark(point)) host.slideUnderMark(point)
        }
    }

    private fun ask(onAnswer: (PickedPoint?) -> Unit) {
        val choice = choices
        askedAt = host.now
        host.ask(stops()) { point ->
            if (choice != choices) return@ask
            if (point != null && point != picked) {
                picked = point
                host.pickedChanged()
            }
            onAnswer(point)
        }
    }

    private companion object {
        // MapModel.swift, pickSettleSeconds.
        const val SETTLE_MS = 200L
    }
}
