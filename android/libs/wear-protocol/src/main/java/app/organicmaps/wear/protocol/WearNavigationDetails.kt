package app.organicmaps.wear.protocol

/** Ephemeral navigation details sent from the phone while navigation is active. */
data class WearNavigationDetails(
    val distanceToTurn: WearDistance? = null,
    val nextStreet: String? = null,
    val remainingDistance: WearDistance? = null,
    val remainingTimeSeconds: Int? = null,
    /** The next turn, in the order of the core's routing::turns::CarDirection. */
    val turn: Int? = null,
    val roundaboutExit: Int? = null,
    val metersToTurn: Double? = null,
    val metersLeft: Double? = null,
    /** Of the route passed, from 0 to 1. */
    val completion: Double? = null,
)
