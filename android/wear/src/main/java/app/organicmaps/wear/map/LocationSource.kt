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

/**
 * Where the positions come from; asked from the UI thread, they come on it: one, or several that waited together
 * (PWR-19), in the order of their times ([inOrder]).
 */
internal interface LocationSource {
    /**
     * `isFine`: ten meters or better, by the GPS; else hundreds of meters. At most one position per `distanceMeters`
     * and interval.
     */
    data class Request(val isFine: Boolean, val distanceMeters: Float, val intervalMs: Long) {
        companion object {
            // Between positions; on a rest seldom (our choice: the user is back on the guidance some steps after it).
            private const val INTERVAL_MS = 1000L
            private const val REST_INTERVAL_MS = 15_000L

            /**
             * Ten meters for a map looked at, the best for guidance. On a rest the core asks for coarse ones; here the
             * GPS looks now and then instead, not to miss the user leaving. One awaited comes standing too.
             */
            fun of(plan: PowerPlan, isResting: Boolean, isAwaited: Boolean) = Request(
                isFine = isResting || plan.location != LocationAccuracy.COARSE,
                distanceMeters = if (isAwaited) 0f else plan.distanceFilterMeters.toFloat(),
                intervalMs = if (isResting) REST_INTERVAL_MS else INTERVAL_MS,
            )

            /** Each position, standing too, for its accuracy only (PowerPlan.followsAccuracy). */
            val EACH = Request(isFine = true, distanceMeters = 0f, intervalMs = INTERVAL_MS)
        }
    }

    /** Nothing happens for the request that runs already. */
    fun start(request: Request, onLocations: (List<Location>) -> Unit)

    fun stop()

    companion object {
        /** By their own times, the newest last; one that came twice stays twice, the core drops it. */
        fun inOrder(locations: List<Location>): List<Location> = locations.sortedBy { it.elapsedRealtimeNanos }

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

/**
 * The positions by the power plan and, beside them, each one without the filter for the circle of the accuracy alone:
 * what is recorded and the guidance go by the filter's.
 */
internal class PositionSource(private val filtered: LocationSource, private val each: LocationSource) {
    /** No [plan] without the location access. */
    fun update(
        plan: PowerPlan?,
        request: LocationSource.Request,
        onLocation: (newest: Location, earlier: List<Location>) -> Unit,
        onAccuracy: (Location) -> Unit,
    ) {
        if (plan?.followsAccuracy == true) {
            each.start(LocationSource.Request.EACH) { onAccuracy(it.last()) }
        } else {
            each.stop()
        }
        if (plan == null || plan.location == LocationAccuracy.OFF) {
            filtered.stop()
        } else {
            filtered.start(request) { onLocation(it.last(), it.dropLast(1)) }
        }
    }
}

private class Fused(context: Context) : LocationSource {
    private val client = LocationServices.getFusedLocationProviderClient(context)
    private var callback: LocationCallback? = null
    private var running: LocationSource.Request? = null

    @SuppressLint("MissingPermission")
    override fun start(request: LocationSource.Request, onLocations: (List<Location>) -> Unit) {
        if (request == running) return
        stop()
        running = request
        val priority =
            if (request.isFine) Priority.PRIORITY_HIGH_ACCURACY else Priority.PRIORITY_BALANCED_POWER_ACCURACY
        val locationRequest =
            LocationRequest
                .Builder(priority, request.intervalMs)
                .setMinUpdateDistanceMeters(request.distanceMeters)
                .build()
        val newCallback =
            object : LocationCallback() {
                override fun onLocationResult(result: LocationResult) {
                    if (result.locations.isNotEmpty()) onLocations(LocationSource.inOrder(result.locations))
                }
            }
        callback = newCallback
        client
            .requestLocationUpdates(locationRequest, newCallback, Looper.getMainLooper())
            .addOnFailureListener { Log.w(TAG, "No positions", it) }
    }

    override fun stop() {
        callback?.let { client.removeLocationUpdates(it) }
        callback = null
        running = null
    }
}

private class PlatformGps(context: Context) : LocationSource {
    private val manager = context.getSystemService(LocationManager::class.java)
    private var listener: LocationListener? = null
    private var running: LocationSource.Request? = null

    @SuppressLint("MissingPermission")
    override fun start(request: LocationSource.Request, onLocations: (List<Location>) -> Unit) {
        if (request == running) return
        stop()
        running = request
        val provider = if (request.isFine) LocationManager.GPS_PROVIDER else LocationManager.FUSED_PROVIDER
        val available = manager?.allProviders?.contains(provider) == true
        val chosen = if (available) provider else LocationManager.GPS_PROVIDER
        val newListener =
            object : LocationListener {
                override fun onLocationChanged(location: Location) = onLocations(listOf(location))

                // By default each goes the way of a single one, to the guidance too.
                override fun onLocationChanged(locations: List<Location>) =
                    onLocations(LocationSource.inOrder(locations))
            }
        listener = newListener
        manager?.requestLocationUpdates(
            chosen,
            request.intervalMs,
            request.distanceMeters,
            newListener,
            Looper.getMainLooper(),
        )
    }

    override fun stop() {
        listener?.let { manager?.removeUpdates(it) }
        listener = null
        running = null
    }
}

private const val TAG = "LocationSource"
