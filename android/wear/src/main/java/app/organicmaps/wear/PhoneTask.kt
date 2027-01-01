package app.organicmaps.wear

import android.app.Notification
import android.app.NotificationManager
import android.content.Context
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.route.NavigationTask
import app.organicmaps.wear.route.RouteType

/**
 * The phone's navigation shown on the map as a task of the system: its Ongoing Activity keeps the watch with the map
 * after the wrist was down, and its icon on the watch face leads back to it. Nothing runs for it, in the foreground or
 * behind. It tells no turn: behind the face the phone's guidance is not listened to. The notification itself is the
 * only state: it outlives the process, and the system takes it away when the phone is silent for too long.
 */
internal object PhoneTask {
    const val NOTIFICATION_ID = 2
    private const val KEY_SENT = "app.organicmaps.wear.SENT"

    fun isDue(isPhoneGuiding: Boolean, hasOwnOuting: Boolean, seenAtMillis: Long, nowMillis: Long): Boolean =
        isPhoneGuiding && !hasOwnOuting && lastsMillis(seenAtMillis, nowMillis) > 0

    /** For as long as the phone's word is its state now (WearNavigationData.SentRoute.CURRENT). */
    fun lastsMillis(seenAtMillis: Long, nowMillis: Long): Long =
        WearNavigationData.SEND_CURRENT_MS - (nowMillis - seenAtMillis).coerceAtLeast(0)

    /** Of what the phone sent; once: the phone's later words make it last ([heard]). */
    fun show(context: Context, navigationId: Long, type: RouteType, seenAtMillis: Long) {
        val manager = manager(context)
        if (manager.shown()?.sent == navigationId) return
        val content = NavigationTask.Content(type.icon, context.getString(R.string.watch_route_from_phone), "")
        val notification =
            NavigationTask.build(context, content, NOTIFICATION_ID) {
                extras.putLong(KEY_SENT, navigationId)
                setTimeoutAfter(lastsMillis(seenAtMillis, System.currentTimeMillis()))
            }
        manager.notify(NOTIFICATION_ID, notification)
    }

    fun cancel(context: Context) = manager(context).cancel(NOTIFICATION_ID)

    /** The phone's state, with the app away too: it lasts on, or goes with the navigation it is of. */
    fun heard(context: Context, mode: WearNavigationMode?, navigationId: Long, seenAtMillis: Long) {
        val manager = manager(context)
        val shown = manager.shown() ?: return
        mode ?: return
        val lasts = lastsMillis(seenAtMillis, System.currentTimeMillis())
        if (mode != WearNavigationMode.NAVIGATION || navigationId != shown.sent || lasts <= 0) return cancel(context)
        manager.notify(
            NOTIFICATION_ID,
            Notification.Builder.recoverBuilder(context, shown).setTimeoutAfter(lasts).build(),
        )
    }

    private val Notification.sent: Long get() = extras.getLong(KEY_SENT)

    private fun NotificationManager.shown(): Notification? =
        activeNotifications.find { it.id == NOTIFICATION_ID }?.notification

    private fun manager(context: Context) = context.getSystemService(NotificationManager::class.java)
}
