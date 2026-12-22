package app.organicmaps.wear.protocol

import kotlin.math.asin
import kotlin.math.cos
import kotlin.math.sin
import kotlin.math.sqrt

/**
 * The phone's route, planned or followed: its line as latitude and longitude pairs, its way of travel and the name of
 * where it goes (WearNavigationData.KEY_DESTINATION), null when it has none or comes from an older phone.
 */
class WearRoute(val latLons: FloatArray, val router: WearRouter, val destination: String? = null) {
    /** The line's length on the ground. */
    val meters: Double by lazy {
        (2 until latLons.size step 2).sumOf { i ->
            greatCircleMeters(latLons[i - 2], latLons[i - 1], latLons[i], latLons[i + 1])
        }
    }

    override fun equals(other: Any?) =
        other is WearRoute && router == other.router && destination == other.destination &&
            latLons.contentEquals(other.latLons)

    override fun hashCode() = (latLons.contentHashCode() * 31 + router.hashCode()) * 31 + destination.hashCode()
}

private const val EARTH_RADIUS_METERS = 6_371_008.8

private fun greatCircleMeters(lat1: Float, lon1: Float, lat2: Float, lon2: Float): Double {
    val phi1 = Math.toRadians(lat1.toDouble())
    val phi2 = Math.toRadians(lat2.toDouble())
    val dPhi = phi2 - phi1
    val dLambda = Math.toRadians(lon2.toDouble() - lon1.toDouble())
    val h = sin(dPhi / 2) * sin(dPhi / 2) + cos(phi1) * cos(phi2) * sin(dLambda / 2) * sin(dLambda / 2)
    return 2 * EARTH_RADIUS_METERS * asin(sqrt(h.coerceAtMost(1.0)))
}

/** The phone's routers, in the order of its Router. */
enum class WearRouter { VEHICLE, PEDESTRIAN, BICYCLE, TRANSIT, RULER }

/**
 * The watches take routes on foot and by bicycle only; the others are the phone's alone. A one-line mirror of the watch
 * core's wearable::phone_route::GetWatchVehicle, as the phone does not link that library; WearBridgeTest pins it to the
 * core's routing::RouterType numbers.
 */
val WearRouter.isForWatch: Boolean get() = this == WearRouter.PEDESTRIAN || this == WearRouter.BICYCLE
