package app.organicmaps.wear.route

import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.IBinder
import androidx.core.app.ServiceCompat
import app.organicmaps.wear.AppSession

/**
 * Keeps the app's positions coming while it navigates with the wrist down or behind the watch face; the navigation
 * itself is the [AppSession]'s. It ends with it, and with the process: a route is not followed by a new one.
 */
class NavigationService : Service() {
    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val session = AppSession.current?.takeIf { it.navigator.isActive }
        val notification = session?.task?.notification() ?: NavigationTask.emptyNotification(this)
        ServiceCompat.startForeground(
            this,
            NavigationTask.NOTIFICATION_ID,
            notification,
            ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION,
        )
        if (session == null) stopSelf()
        return START_NOT_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null
}
