package app.organicmaps.wear.route

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.os.SystemClock
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import androidx.core.graphics.drawable.IconCompat
import androidx.wear.ongoing.OngoingActivity
import androidx.wear.ongoing.Status
import app.organicmaps.wear.MapActivity
import app.organicmaps.wear.R
import app.organicmaps.wear.map.MapIcon
import app.organicmaps.wear.ui.PlaceTexts
import kotlin.math.roundToInt

/**
 * The navigation as a task of the system, going on with the app behind the watch face: its foreground service keeps
 * the positions coming, and its Ongoing Activity shows the next turn on the watch face and among the recent apps and
 * leads back to the map, as a workout session does on watchOS.
 */
internal class NavigationTask(private val context: Context, private val navigator: Navigator) {
    private val manager = context.getSystemService(NotificationManager::class.java)
    private var shown: Content? = null
    private var lastUpdate = 0L

    internal data class Content(val icon: Int, val step: String, val left: String, val mapIcon: MapIcon? = null) {
        fun hasSignOf(other: Content) = icon == other.icon && mapIcon == other.mapIcon
    }

    /** Not without the location access: the service's type `location` would make the system throw. */
    fun start() {
        if (!NavigationService.hasLocationAccess(context)) return
        shown = null
        ContextCompat.startForegroundService(context, Intent(context, NavigationService::class.java))
    }

    fun stop() {
        context.stopService(Intent(context, NavigationService::class.java))
    }

    /** A new turn or state shows at once, the distances every few seconds: the watch face is only glanced at. */
    fun update() {
        val content = content()
        val old = shown
        if (content == old) return
        val now = SystemClock.elapsedRealtime()
        if (old != null && content.hasSignOf(old) && now - lastUpdate < UPDATE_MS) return
        lastUpdate = now
        manager?.notify(NOTIFICATION_ID, build(context, content))
        shown = content
    }

    fun notification(): Notification = build(context, content().also { shown = it })

    private fun content(): Content = when (val outing = Outing.of(navigator)) {
        // Counted down to.
        is Outing.None -> Content(navigator.type.icon, context.getString(R.string.map), "")

        is Outing.Recording ->
            Content(
                outing.type.icon,
                context.getString(R.string.watch_workout),
                PlaceTexts.interval(context, (outing.seconds / SECONDS_PER_MINUTE).toInt()) + SEPARATOR +
                    PlaceTexts.distance(outing.meters),
            )

        is Outing.Route ->
            Content(
                outing.step?.icon ?: outing.type.icon,
                outing.step?.text(context) ?: context.getString(R.string.map),
                outing.state?.let {
                    PlaceTexts.interval(context, (it.secondsLeft / SECONDS_PER_MINUTE).roundToInt()) + SEPARATOR +
                        PlaceTexts.distance(it.metersLeft)
                }.orEmpty(),
                outing.step?.mapIcon,
            )
    }

    companion object {
        const val NOTIFICATION_ID = 1
        private const val CHANNEL = "navigation"
        private const val SEPARATOR = " • "
        private const val SECONDS_PER_MINUTE = 60.0
        private const val UPDATE_MS = 5000L

        /** For a service the system starts after the navigation is gone: it must show something before it ends. */
        fun emptyNotification(context: Context): Notification =
            build(context, Content(R.drawable.ic_turn_straight, context.getString(R.string.map), ""))

        /** Shared with the phone's navigation (PhoneTask), which adds its own to it. */
        fun build(
            context: Context,
            content: Content,
            id: Int = NOTIFICATION_ID,
            add: NotificationCompat.Builder.() -> Unit = {},
        ): Notification {
            val title = context.getString(R.string.prefs_group_route)
            context
                .getSystemService(NotificationManager::class.java)
                .createNotificationChannel(NotificationChannel(CHANNEL, title, NotificationManager.IMPORTANCE_LOW))
            val open =
                PendingIntent.getActivity(
                    context,
                    0,
                    Intent(context, MapActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
                    PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
                )
            val sign =
                content.mapIcon?.let { IconCompat.createWithBitmap(it.glyphBitmap()) }
                    ?: IconCompat.createWithResource(context, content.icon)
            val builder =
                NotificationCompat
                    .Builder(context, CHANNEL)
                    .setSmallIcon(sign)
                    .setContentTitle(content.step)
                    .setContentText(content.left)
                    .setContentIntent(open)
                    .setCategory(NotificationCompat.CATEGORY_NAVIGATION)
                    .setVisibility(NotificationCompat.VISIBILITY_PUBLIC)
                    .setOngoing(true)
                    .setSilent(true)
                    .apply(add)
            OngoingActivity
                .Builder(context, id, builder)
                .setStaticIcon(sign.toIcon(context))
                .setTouchIntent(open)
                .setCategory(NotificationCompat.CATEGORY_NAVIGATION)
                .setStatus(Status.Builder().addTemplate(content.step).build())
                .build()
                .apply(context)
            return builder.build()
        }
    }
}
