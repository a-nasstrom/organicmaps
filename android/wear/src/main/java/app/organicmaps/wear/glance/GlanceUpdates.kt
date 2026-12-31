package app.organicmaps.wear.glance

import android.content.ComponentName
import android.content.Context
import android.os.SystemClock
import androidx.wear.tiles.TileService
import androidx.wear.watchface.complications.datasource.ComplicationDataSourceUpdateRequester
import app.organicmaps.wear.route.FaceContent
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.Outing
import app.organicmaps.wear.route.Standing
import java.util.concurrent.TimeUnit

/** Tells the system that the watch face and the tile have something new to show; it then asks for it. */
internal class GlanceUpdates(private val navigator: Navigator, askFace: () -> Unit, askTile: () -> Unit) {
    constructor(context: Context, navigator: Navigator) : this(
        navigator,
        { askFace(context, MapComplicationService::class.java) },
        { TileService.getUpdater(context).requestUpdate(OutingTileService::class.java) },
    ) {
        askFace(context, RecordComplicationService::class.java)
    }

    /** The system takes a new complication once in five minutes on average. */
    val face = Place(TimeUnit.MINUTES.toMillis(5), askFace)

    /** And asks for a tile once in 20 seconds. */
    val tile = Place(TimeUnit.SECONDS.toMillis(20), askTile)
    private var wasAutoPaused = false

    init {
        // At each launch: a tap does nothing on what was given before a force stop, and the outing of an app the system
        // killed is there still.
        askFace()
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
        face.update(content, isResumed)
        tile.update(content, isResumed)
    }

    /** One of the two that show it, not oftener than each [stepMs]. */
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
        /**
         * How long a content is shown without a newer one: not longer after the system killed the app. Much longer than
         * [KEEP_MS]: on a rest no position comes, and the workout's timer stands while the watch sleeps.
         */
        val VALID_MS = TimeUnit.HOURS.toMillis(1)
        private val KEEP_MS = TimeUnit.MINUTES.toMillis(10)

        private fun askFace(context: Context, service: Class<*>) =
            ComplicationDataSourceUpdateRequester.create(context, ComponentName(context, service)).requestUpdateAll()
    }
}
