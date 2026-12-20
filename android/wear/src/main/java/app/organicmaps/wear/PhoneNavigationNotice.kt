package app.organicmaps.wear

import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.content.edit
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.gms.WearNavigationDataMapCodec
import com.google.android.gms.wearable.DataEvent
import com.google.android.gms.wearable.DataEventBuffer
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.WearableListenerService

/**
 * The phone's navigation as the watch tells it apart: its id, OLDER_PHONE for a phone that names none, 0 when the
 * phone does not navigate, null when that is not known (the phone out of reach, its state unreadable). A navigation
 * whose route is lost for a while (a failed reroute) keeps its key.
 */
internal fun phoneNavigationKey(mode: WearNavigationMode?, navigationId: Long): Long? = when (mode) {
    null -> null
    WearNavigationMode.NAVIGATION -> if (navigationId != 0L) navigationId else OLDER_PHONE
    else -> 0L
}

/** An older phone's navigation: told again only after the phone was seen not navigating. */
internal const val OLDER_PHONE = -1L

/**
 * Tells when the phone begins a navigation, by its key (phoneNavigationKey): one not told yet. An unknown state changes
 * nothing, so the phone out of reach for a while is not a new start; only a phone seen not navigating is.
 */
internal class PhoneNavigationStart(told: Long = 0L) {
    var told = told
        private set

    fun update(key: Long?): Boolean {
        key ?: return false
        val started = key != 0L && key != told
        told = key
        return started
    }
}

/**
 * The phone's state item, also with the app closed: Play services start this service for each change. When the phone
 * begins to navigate and the app is not in front, a notification offers its route; the app does not come up by
 * itself. In front, the app shows the route at once (AppState.phoneRouteChanged).
 */
class PhoneNavigationListener : WearableListenerService() {
    override fun onDataChanged(events: DataEventBuffer) {
        val state = events.lastOrNull { it.dataItem.uri.path == WearNavigationData.PATH_NAVIGATION_STATE } ?: return
        val key =
            if (state.type == DataEvent.TYPE_DELETED) {
                0L
            } else {
                try {
                    val map = DataMapItem.fromDataItem(state.dataItem).dataMap
                    phoneNavigationKey(
                        WearNavigationDataMapCodec.decode(map),
                        WearNavigationDataMapCodec.decodeNavigationId(map),
                    )
                } catch (e: IllegalStateException) {
                    Log.w(TAG, "Cannot read the phone's state", e)
                    null
                }
            }
        PhoneNavigationNotice.update(this, key)
    }

    private companion object {
        const val TAG = "PhoneNavigation"
    }
}

/** The notification of the phone's navigation. Main thread. */
internal object PhoneNavigationNotice {
    /** The app is in front: it shows the phone's route itself. */
    @Volatile
    var isAppInFront = false

    /** The phone's navigation by its key (phoneNavigationKey). */
    fun update(context: Context, key: Long?) {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        // Kept across the service's processes: a navigation is told once, not at every change of its route.
        val start = PhoneNavigationStart(prefs.getLong(KEY_TOLD, 0L))
        val started = start.update(key)
        prefs.edit { putLong(KEY_TOLD, start.told) }
        when {
            key == 0L -> cancel(context)
            started && !isAppInFront -> show(context)
        }
    }

    fun cancel(context: Context) {
        context.getSystemService(NotificationManager::class.java).cancel(NOTIFICATION_ID)
    }

    private fun show(context: Context) {
        val manager = context.getSystemService(NotificationManager::class.java)
        if (!manager.areNotificationsEnabled()) return
        val title = context.getString(R.string.watch_phone_navigation_started)
        manager.createNotificationChannel(
            NotificationChannel(CHANNEL, context.getString(R.string.watch_route_from_phone), IMPORTANCE),
        )
        val open =
            PendingIntent.getActivity(
                context,
                REQUEST,
                Intent(context, MapActivity::class.java)
                    .putExtra(EXTRA_PHONE_ROUTE, true)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP),
                PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
            )
        val notification =
            NotificationCompat
                .Builder(context, CHANNEL)
                .setSmallIcon(R.drawable.ic_phone)
                .setContentTitle(title)
                .setContentIntent(open)
                .addAction(R.drawable.ic_phone, context.getString(R.string.show), open)
                .setAutoCancel(true)
                .setCategory(NotificationCompat.CATEGORY_NAVIGATION)
                .setVisibility(NotificationCompat.VISIBILITY_PUBLIC)
                .build()
        manager.notify(NOTIFICATION_ID, notification)
    }

    /** MapActivity opened from the notification: the phone's route is shown. */
    const val EXTRA_PHONE_ROUTE = "phoneRoute"

    private const val PREFS = "phone_navigation"
    private const val KEY_TOLD = "told"
    private const val CHANNEL = "phone_navigation"
    private const val IMPORTANCE = NotificationManager.IMPORTANCE_HIGH

    // NavigationTask's ongoing notification is 1.
    private const val NOTIFICATION_ID = 2
    private const val REQUEST = 1
}
