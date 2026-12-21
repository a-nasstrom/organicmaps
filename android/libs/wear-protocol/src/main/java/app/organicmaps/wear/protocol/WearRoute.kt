package app.organicmaps.wear.protocol

/** The phone's route, planned or followed: its line as latitude and longitude pairs and its way of travel. */
class WearRoute(val latLons: FloatArray, val router: WearRouter) {
    override fun equals(other: Any?) =
        other is WearRoute && router == other.router && latLons.contentEquals(other.latLons)

    override fun hashCode() = latLons.contentHashCode() * 31 + router.hashCode()
}

/** The phone's routers, in the order of its Router. */
enum class WearRouter { VEHICLE, PEDESTRIAN, BICYCLE, TRANSIT, RULER }

/**
 * The watches take routes on foot and by bicycle only; the others are the phone's alone. A one-line mirror of the watch
 * core's wearable::phone_route::GetWatchVehicle, as the phone does not link that library; WearBridgeTest pins it to the
 * core's routing::RouterType numbers.
 */
val WearRouter.isForWatch: Boolean get() = this == WearRouter.PEDESTRIAN || this == WearRouter.BICYCLE
