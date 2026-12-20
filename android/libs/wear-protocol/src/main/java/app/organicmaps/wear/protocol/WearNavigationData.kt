package app.organicmaps.wear.protocol

import java.nio.ByteBuffer

/**
 * Wire contract shared by the phone bridge and the watch app: Data Layer paths and payload keys,
 * plus a protocol version so the two independently-updatable APKs can detect a mismatch.
 */
object WearNavigationData {
    const val CAPABILITY_PHONE_APP = "organic_maps_phone_app"

    // Dynamic: advertised by the watch only while its UI is listening for navigation.
    const val CAPABILITY_ACTIVE_WATCH_UI = "organic_maps_active_navigation_watch_ui"
    const val PATH_NAVIGATION_STATE = "/organicmaps/navigation/state"

    // MessageClient path for transient navigation details sent on source updates and resends.
    const val PATH_NAVIGATION_DETAILS = "/organicmaps/navigation/details"

    // Watch -> phone request: the phone ends its navigation named by stopRequest; an empty answer once it has, also
    // when another navigation runs, which it leaves.
    const val PATH_STOP_NAVIGATION = "/organicmaps/navigation/stop"

    // Bump only for incompatible changes. Decoders ignore unknown keys, so additive keys need no bump;
    // a bump makes peers on the previous version treat the payload as unavailable.
    const val VERSION = 1

    const val KEY_VERSION = "version"
    const val KEY_MODE = "mode"

    const val KEY_DISTANCE_TO_TURN_VALUE = "distance_to_turn_value"
    const val KEY_DISTANCE_TO_TURN_UNIT = "distance_to_turn_unit"
    const val KEY_NEXT_STREET = "next_street"
    const val KEY_REMAINING_DISTANCE_VALUE = "remaining_distance_value"
    const val KEY_REMAINING_DISTANCE_UNIT = "remaining_distance_unit"
    const val KEY_REMAINING_TIME_SECONDS = "remaining_time_seconds"

    // The route on the state item, as the Apple Watch's WatchRouteState: none when there is none.
    const val KEY_ROUTE = "route"
    const val KEY_ROUTER = "router"

    // The phone's navigation while it navigates: its start time in milliseconds. A phone that sends it handles
    // PATH_STOP_NAVIGATION; an older one does not.
    const val KEY_NAVIGATION_ID = "navigation_id"

    // The details as the watch's own guidance shows them.
    const val KEY_TURN = "turn"
    const val KEY_ROUNDABOUT_EXIT = "roundabout_exit"
    const val KEY_METERS_TO_TURN = "meters_to_turn"
    const val KEY_METERS_LEFT = "meters_left"
    const val KEY_COMPLETION = "completion"

    fun stopRequest(navigationId: Long): ByteArray = ByteBuffer.allocate(Long.SIZE_BYTES).putLong(navigationId).array()

    /** The navigation a stop request names; null for a malformed one. */
    fun stopRequestId(data: ByteArray): Long? = if (data.size == Long.SIZE_BYTES) ByteBuffer.wrap(data).long else null
}
