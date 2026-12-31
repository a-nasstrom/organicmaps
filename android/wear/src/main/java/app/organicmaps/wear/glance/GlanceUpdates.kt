package app.organicmaps.wear.glance

import android.content.Context
import android.os.SystemClock
import androidx.wear.tiles.TileService
import app.organicmaps.wear.route.FaceContent
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Outing
import app.organicmaps.wear.route.Standing
import java.util.concurrent.TimeUnit

/** Tells the system that the tile has something new to show; it then asks for it. */
internal class GlanceUpdates(private val navigator: Navigator, askTile: () -> Unit) {
    constructor(context: Context, navigator: Navigator) : this(
        navigator,
        { TileService.getUpdater(context).requestUpdate(OutingTileService::class.java) },
    )

    /** The system asks for a tile once in 20 seconds. */
    val tile = Place(TimeUnit.SECONDS.toMillis(20), askTile)
    private var wasAutoPaused = false

    init {
        // At each launch: the outing of an app the system killed is there still.
        askTile()
    }

    /** After anything that may change what is shown. */
    fun update() {
        val outing = Outing.of(navigator)
        val isAutoPaused = (outing as? Outing.Route)?.standing == Standing.AUTO_PAUSED
        // The arrival moved on while the user stood: at once then.
        val isResumed = wasAutoPaused && !isAutoPaused
        wasAutoPaused = isAutoPaused
        val content = FaceContent.of(outing, System.currentTimeMillis())
        tile.update(content, isResumed)
    }

    /** A place that shows it, not oftener than each [stepMs]. */
    inner class Place(private val stepMs: Long, private val ask: () -> Unit) {
        private var shown: FaceContent = FaceContent.Rest
        private var shownAt = 0L

        // The start and the end of an outing are always told; the rest only once the system asked since the start, so
        // nothing is sent when we are not there.
        private var isThere = false

        internal fun update(content: FaceContent, isAtOnce: Boolean) {
            val millis = SystemClock.elapsedRealtime() - shownAt
            if ((content == FaceContent.Rest) != (shown == FaceContent.Rest)) {
                isThere = false
            } else {
                val isKept = content != FaceContent.Rest && millis >= KEEP_MS
                val isDue = content.isDue(shown, isAtOnce || millis >= stepMs)
                if (!isThere || !(isKept || isDue)) return
            }
            show(content)
            ask()
        }

        /** The system asks for it. */
        fun asked(): FaceContent {
            isThere = true
            return FaceContent.of(Outing.of(navigator), System.currentTimeMillis()).also(::show)
        }

        private fun show(content: FaceContent) {
            shown = content
            shownAt = SystemClock.elapsedRealtime()
        }
    }

    companion object {
        /** How long a content is shown without a newer one: not longer after the system killed the app. */
        val VALID_MS = TimeUnit.MINUTES.toMillis(15)
        private val KEEP_MS = TimeUnit.MINUTES.toMillis(10)
    }
}
