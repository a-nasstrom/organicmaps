package app.organicmaps.wear.route

import android.Manifest
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.core.app.ServiceCompat
import app.organicmaps.wear.AppSession

/**
 * Keeps the app's positions and sensors coming while it navigates, a workout runs or is counted down to, with the wrist
 * down or behind the watch face; the navigation itself is the [AppSession]'s. It ends with it, and with the process: a
 * route is not followed by a new one.
 */
class NavigationService : Service() {
    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val session = AppSession.current?.takeIf { it.navigator.isActive || it.navigator.countdown.isRunning }
        val notification = session?.task?.notification() ?: NavigationTask.emptyNotification(this)
        val measures = session != null && session.sensors.hasAccess && session.navigator.workout.type.isMeasured
        ServiceCompat.startForeground(
            this,
            NavigationTask.NOTIFICATION_ID,
            notification,
            types(hasLocationAccess(this), measures),
        )
        if (session == null) stopSelf()
        return START_NOT_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null

    companion object {
        fun hasLocationAccess(context: Context): Boolean =
            context.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) ==
                PackageManager.PERMISSION_GRANTED ||
                context.checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) ==
                PackageManager.PERMISSION_GRANTED

        // Each type only with its access: from API 34 the system throws otherwise. NavigationTask does not start the
        // service without the location access, so with it the type is never empty.
        internal fun types(hasLocation: Boolean, measures: Boolean, sdk: Int = Build.VERSION.SDK_INT): Int {
            val location = if (hasLocation) ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION else 0
            if (!measures || sdk < Build.VERSION_CODES.UPSIDE_DOWN_CAKE) return location
            return location or ServiceInfo.FOREGROUND_SERVICE_TYPE_HEALTH
        }
    }
}
