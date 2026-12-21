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

    // While the phone navigates what it sent, its details come every 2 s at least (resent when unchanged); with none
    // for this long the watch counts the phone as lost and offers to go on by itself. As WatchProtocol.phoneLostAfter
    // on the Apple Watch.
    const val PHONE_LOST_MS = 20_000L

    // Watch -> phone request: the phone ends its navigation named by stopRequest; an empty answer once it has, also
    // when another navigation runs, which it leaves.
    const val PATH_STOP_NAVIGATION = "/organicmaps/navigation/stop"

    // A stop not delivered within this is dropped by the phone, and the watch, which waits this long for the answer,
    // tells it could not reach the phone: no stop lands minutes later. As WatchProtocol.stopMaxAge on the Apple Watch.
    const val STOP_MAX_AGE_MS = 10_000L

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

    /** A stop of the navigation the watch names, with the watch's time of sending it. */
    data class StopRequest(val navigationId: Long, val sentAtMillis: Long) {
        /** Still in time: later, the watch has told the user it could not reach the phone. */
        fun isInTime(nowMillis: Long): Boolean = nowMillis - sentAtMillis <= STOP_MAX_AGE_MS
    }

    fun stopRequest(navigationId: Long, sentAtMillis: Long): ByteArray =
        ByteBuffer.allocate(2 * Long.SIZE_BYTES).putLong(navigationId).putLong(sentAtMillis).array()

    /** The stop a request names; null for a malformed one or one without its time (an older watch). */
    fun readStopRequest(data: ByteArray): StopRequest? {
        if (data.size != 2 * Long.SIZE_BYTES) return null
        val buffer = ByteBuffer.wrap(data)
        return StopRequest(buffer.long, buffer.long)
    }
}
