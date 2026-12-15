package app.organicmaps.wear.map

import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.ApplicationInfo
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Looper
import android.util.Log
import com.google.android.gms.common.ConnectionResult
import com.google.android.gms.common.GoogleApiAvailability
import com.google.android.gms.location.LocationCallback
import com.google.android.gms.location.LocationRequest
import com.google.android.gms.location.LocationResult
import com.google.android.gms.location.LocationServices
import com.google.android.gms.location.Priority

/** Where the positions come from; asked from the UI thread, they come on it. */
internal interface LocationSource {
    /** `fine`: ten meters or better, by the GPS; else hundreds of meters. At most one position per `distanceMeters`. */
    fun start(fine: Boolean, distanceMeters: Float, onLocation: (Location) -> Unit)

    fun stop()

    companion object {
        /**
         * The fused provider of Google Play services: the watch's GPS or the phone's position for watches without
         * one, as the watchOS app gets them from Core Location. The platform's GPS without Play services, and in a
         * debug build when asked (`adb shell am start -n app.organicmaps.debug/app.organicmaps.wear.MapActivity
         * --ez platformGps true`): the emulators' fused provider stops the GPS of a watch that never moves.
         */
        fun create(context: Context, platformGps: Boolean): LocationSource {
            val debug = context.applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE != 0
            val services = GoogleApiAvailability.getInstance().isGooglePlayServicesAvailable(context)
            return if ((debug && platformGps) || services != ConnectionResult.SUCCESS) {
                PlatformGps(context)
            } else {
                Fused(context)
            }
        }
    }
}

private class Fused(context: Context) : LocationSource {
    private val client = LocationServices.getFusedLocationProviderClient(context)
    private var callback: LocationCallback? = null

    @SuppressLint("MissingPermission")
    override fun start(fine: Boolean, distanceMeters: Float, onLocation: (Location) -> Unit) {
        stop()
        val priority = if (fine) Priority.PRIORITY_HIGH_ACCURACY else Priority.PRIORITY_BALANCED_POWER_ACCURACY
        val request =
            LocationRequest
                .Builder(priority, INTERVAL_MS)
                .setMinUpdateDistanceMeters(distanceMeters)
                .build()
        val newCallback =
            object : LocationCallback() {
                override fun onLocationResult(result: LocationResult) {
                    result.lastLocation?.let(onLocation)
                }
            }
        callback = newCallback
        client
            .requestLocationUpdates(request, newCallback, Looper.getMainLooper())
            .addOnFailureListener { Log.w(TAG, "No positions", it) }
    }

    override fun stop() {
        callback?.let { client.removeLocationUpdates(it) }
        callback = null
    }
}

private class PlatformGps(context: Context) : LocationSource {
    private val manager = context.getSystemService(LocationManager::class.java)
    private var listener: LocationListener? = null

    @SuppressLint("MissingPermission")
    override fun start(fine: Boolean, distanceMeters: Float, onLocation: (Location) -> Unit) {
        stop()
        val provider = if (fine) LocationManager.GPS_PROVIDER else LocationManager.FUSED_PROVIDER
        val available = manager?.allProviders?.contains(provider) == true
        val chosen = if (available) provider else LocationManager.GPS_PROVIDER
        val newListener = LocationListener { onLocation(it) }
        listener = newListener
        manager?.requestLocationUpdates(chosen, INTERVAL_MS, distanceMeters, newListener, Looper.getMainLooper())
    }

    override fun stop() {
        listener?.let { manager?.removeUpdates(it) }
        listener = null
    }
}

private const val TAG = "LocationSource"
private const val INTERVAL_MS = 1000L
