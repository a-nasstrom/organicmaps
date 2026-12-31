package app.organicmaps.wear.map

import android.os.SystemClock
import app.organicmaps.wear.core.WearMapNative

/** The map's zoom: the way to another, and when it changed last, by the user's hand too. */
internal class MapZooming {
    var zoom = DEFAULT_ZOOM

    private var animation: ZoomAnimation? = null

    // Where the crown asks, null when the zoom does not follow it.
    private var turned: Double? = null
    private var changedAt = 0L

    // When the user zoomed last, by whatever means: the auto zoom waits (wearable::screen::GetAutoZoom).
    private var byHandAt = 0L

    /** The same for the ring of scale, 0 for none: once hidden it does not come back by itself. */
    var ringAt = 0L
        private set

    val isAnimating: Boolean get() = animation != null || turned != null

    /** The zoom the map goes to: where the animation or the crown's glide ends while one runs. */
    val target: Double get() = turned ?: animation?.to ?: zoom

    /** Until the frame is composed for the zoom it ended at. */
    val isSettling: Boolean get() = SystemClock.uptimeMillis() - changedAt < SETTLE_MS

    val isBusy: Boolean get() = isAnimating || isSettling

    val secondsSinceByHand: Double get() = (SystemClock.uptimeMillis() - byHandAt) / MS_PER_S

    /** The zoom an outing asks for; null to stay. */
    fun auto(isBicycle: Boolean, speed: Double): Double? =
        WearMapNative.nativeAutoZoom(target, isBicycle, speed, secondsSinceByHand).takeIf { it != target }

    /** The auto zoom waits, the ring of scale is shown. */
    fun byHand() {
        byHandAt = SystemClock.uptimeMillis()
        ringAt = byHandAt
    }

    fun hideRing() {
        ringAt = 0
    }

    /** By the crown: smoothly after it, or at once. */
    fun turn(delta: Double, isSmooth: Boolean) {
        val asked = (target + delta).coerceIn(MapCamera.MIN_ZOOM, MapCamera.MAX_ZOOM)
        animation = null
        turned = asked.takeIf { isSmooth }
        if (!isSmooth) zoom = asked
        changedAt = SystemClock.uptimeMillis()
        byHand()
    }

    /** Begun at [start] of the uptime. */
    fun animate(target: Double, start: Long, isByHand: Boolean) {
        turned = null
        animation = ZoomAnimation(zoom, target, start, isByHand)
    }

    /** [seconds] after the last one; true once the zoom is there. */
    fun step(now: Long, seconds: Double): Boolean {
        turned?.let {
            zoom = WearMapNative.nativeGlideZoom(zoom, it, seconds)
            changedAt = now
            if (zoom != it) return false
            turned = null
        }
        val current = animation ?: return true
        val (reached, isThere) = current.at(now)
        zoom = reached
        changedAt = now
        if (current.isByHand) byHand()
        if (!isThere) return false
        animation = null
        return true
    }

    /** At once where it goes. */
    fun end() {
        zoom = target
        turned = null
        animation = null
    }

    companion object {
        // Frames composed while dragging come at most every 1/15 s; the zoom settles after two of them.
        const val SETTLE_MS = 2 * 1000L / 15
        private const val DEFAULT_ZOOM = 15.0
        private const val MS_PER_S = 1000.0
    }
}
