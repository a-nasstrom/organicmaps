package app.organicmaps.wear.route

import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.core.app.ServiceCompat
import app.organicmaps.wear.AppSession

/**
 * Keeps the app's positions and sensors coming while it navigates or a workout runs with the wrist down or behind the
 * watch face; the navigation itself is the [AppSession]'s. It ends with it, and with the process: a route is not
 * followed by a new one.
 */
class NavigationService : Service() {
    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val session = AppSession.current?.takeIf { it.navigator.isActive }
        val notification = session?.task?.notification() ?: NavigationTask.emptyNotification(this)
        val measures = session != null && session.sensors.hasAccess && session.navigator.workout.type.isMeasured
        ServiceCompat.startForeground(this, NavigationTask.NOTIFICATION_ID, notification, types(measures))
        if (session == null) stopSelf()
        return START_NOT_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null

    // The sensors' type only with their access: the system refuses the service otherwise.
    private fun types(measures: Boolean): Int {
        val location = ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION
        if (!measures || Build.VERSION.SDK_INT < Build.VERSION_CODES.UPSIDE_DOWN_CAKE) return location
        return location or ServiceInfo.FOREGROUND_SERVICE_TYPE_HEALTH
    }
}
