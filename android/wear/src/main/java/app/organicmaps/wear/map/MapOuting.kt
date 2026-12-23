package app.organicmaps.wear.map

/** What goes on for the map: a navigation of the watch or of the phone, a workout. */
internal data class MapOuting(
    val isNavigating: Boolean = false,
    val isPhoneGuiding: Boolean = false,
    val isTracking: Boolean = false,
) {
    /** Along a route, the phone's too, as on watchOS. */
    val isGuided: Boolean get() = isNavigating || isPhoneGuiding
    val isOuting: Boolean get() = isGuided || isTracking

    /** The precise positions are needed (PowerState): not along the phone's route, the phone guides by its own. */
    val isActive: Boolean get() = isNavigating || isTracking
}
