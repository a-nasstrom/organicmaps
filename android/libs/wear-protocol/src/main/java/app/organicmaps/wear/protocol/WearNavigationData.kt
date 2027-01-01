package app.organicmaps.wear.protocol

import java.nio.ByteBuffer

/**
 * Wire contract shared by the phone bridge and the watch app: Data Layer paths and payload keys,
 * plus a protocol version so the two independently-updatable APKs can detect a mismatch.
 */
object WearNavigationData {
    const val CAPABILITY_PHONE_APP = "organic_maps_phone_app"

    // The watch app is installed (res/values/wear.xml of android/wear), in reach or not.
    const val CAPABILITY_WATCH_APP = "organic_maps_watch_app"

    /**
     * The link that brings the watch's map to the front and nothing else (MapActivity's filter): of the phone's own
     * variant of the app, as the Data Layer pairs them by the same package.
     */
    fun mapLink(packageName: String): String = "om-watch://$packageName/map"

    // Dynamic: advertised by the watch only while its UI is listening for navigation.
    const val CAPABILITY_ACTIVE_WATCH_UI = "organic_maps_active_navigation_watch_ui"
    const val PATH_NAVIGATION_STATE = "/organicmaps/navigation/state"

    // MessageClient path for transient navigation details sent on source updates and resends.
    const val PATH_NAVIGATION_DETAILS = "/organicmaps/navigation/details"

    // MessageClient path for the phone's "still here" while it navigates what it sent and has no fresh details to
    // resend (no position): every 2 s at least the watch hears the details or this, with no payload.
    const val PATH_NAVIGATION_ALIVE = "/organicmaps/navigation/alive"

    // With nothing from a phone that sends PATH_NAVIGATION_ALIVE (KEY_PHONE_LINK 2) for this long while it navigates
    // what it sent, the watch counts it as lost and offers to go on by itself; an older phone is never judged so. As
    // WatchProtocol.phoneLostAfter on the Apple Watch.
    const val PHONE_LOST_MS = 20_000L

    // Watch -> phone request: the phone ends its navigation named by stopRequest; an empty answer once it has, also
    // when another navigation runs, which it leaves.
    const val PATH_STOP_NAVIGATION = "/organicmaps/navigation/stop"

    // A stop that reaches the phone later than STOP_ACCEPT_MS after the watch sent it is dropped; the watch waits
    // STOP_WAIT_MS for the answer, then tells it could not reach the phone. The phone's limit is the shorter, so that
    // a stop it still does is answered before the watch gives up: none lands after the watch said it failed. As
    // WatchProtocol.stopAcceptAge and .stopWait on the Apple Watch.
    const val STOP_ACCEPT_MS = 8_000L
    const val STOP_WAIT_MS = 10_000L

    // A route the user sent (KEY_NAVIGATION_ID, the time of the send) is asked about only within this time of the send
    // as the watch reads it: later, a question would come out of context (wearos P2-6), and the route stays in the
    // menu, shown on the map when the watch is free. Some seconds reach a watch in reach; a minute covers raising the
    // wrist after the send. As WatchProtocol.sendAskedAge on the Apple Watch.
    const val SEND_ASKED_MS = 120_000L

    /** Whether the user's send is recent enough to ask about; a watch clock behind the phone's counts as recent. */
    fun isRecentSend(navigationId: Long, nowMillis: Long): Boolean =
        navigationId != 0L && nowMillis - navigationId <= SEND_ASKED_MS

    // The state item outlives the phone's app: killed or replaced, it clears nothing until it starts again (wearos run
    // 2, P2-6). So while what the user sent lasts, the phone writes the time on the item (KEY_SEEN_AT) with every
    // change and at least every SEND_RENEW_MS, and the watch takes a route by how long its phone has been silent
    // (sentRoute). An older phone writes no time: the send's own counts. As WatchProtocol.sendRenewInterval,
    // .sendCurrentAge and .sendKeptAge on the Apple Watch.
    const val KEY_SEEN_AT = "seen_at"
    const val SEND_RENEW_MS = 10 * 60_000L

    // Several renewals and the half an hour the system may hold one back.
    const val SEND_CURRENT_MS = 60 * 60_000L

    // A day's outing whose phone died on the way: its route can still be taken from the menu.
    const val SEND_KEPT_MS = 12 * 60 * 60_000L

    /** What a sent route is to the watch: the phone's state now, only the menu's row, or nothing. */
    enum class SentRoute { CURRENT, MENU_ONLY, GONE }

    /** By the phone's last word (KEY_SEEN_AT, its packets); a watch clock behind the phone's counts as current. */
    fun sentRoute(seenAtMillis: Long, nowMillis: Long): SentRoute {
        val silence = nowMillis - seenAtMillis
        return when {
            silence <= SEND_CURRENT_MS -> SentRoute.CURRENT
            silence <= SEND_KEPT_MS -> SentRoute.MENU_ONLY
            else -> SentRoute.GONE
        }
    }

    // What the phone's side of the link knows, on its state item while it sent something; absent (1) from an older
    // phone. 2: it takes a stop with the watch's time of sending it (16 bytes; an older phone reads exactly 8), and it
    // says it is here every 2 s while it navigates (PATH_NAVIGATION_ALIVE).
    const val KEY_PHONE_LINK = "phone_link"
    const val PHONE_LINK_TIMED_STOP = 2
    const val PHONE_LINK_ALIVE = 2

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

    // The name of where the route goes, as the phone shows it; none for a point without one. An older watch ignores it.
    const val KEY_DESTINATION = "destination"

    // The phone's navigation while it navigates: its start time in milliseconds. A phone that sends it handles
    // PATH_STOP_NAVIGATION; an older one does not.
    const val KEY_NAVIGATION_ID = "navigation_id"

    // The send is not the user's own but by the phone's switch "Show on watch", at the start of a navigation: the watch
    // asks nothing and taps nothing. An older watch ignores it and asks as of any send; an older phone writes none. As
    // WatchRouteState.isAutomatic on the Apple Watch.
    const val KEY_AUTOMATIC = "automatic"

    // The details as the watch's own guidance shows them.
    const val KEY_TURN = "turn"
    const val KEY_ROUNDABOUT_EXIT = "roundabout_exit"
    const val KEY_METERS_TO_TURN = "meters_to_turn"
    const val KEY_METERS_LEFT = "meters_left"
    const val KEY_COMPLETION = "completion"

    /**
     * A stop of the navigation the watch names, with the watch's time of sending it; without it (8 bytes, an older
     * watch, or a watch talking to an older phone) the stop is taken as in time.
     */
    data class StopRequest(val navigationId: Long, val sentAtMillis: Long?) {
        /** Still in time: later, the watch has told the user it could not reach the phone. */
        fun isInTime(nowMillis: Long): Boolean = sentAtMillis == null || nowMillis - sentAtMillis <= STOP_ACCEPT_MS
    }

    /** 16 bytes with the time, 8 without it; the 8 are what a phone of any version reads. */
    fun stopRequest(navigationId: Long, sentAtMillis: Long?): ByteArray {
        val buffer = ByteBuffer.allocate(if (sentAtMillis == null) Long.SIZE_BYTES else 2 * Long.SIZE_BYTES)
        buffer.putLong(navigationId)
        sentAtMillis?.let(buffer::putLong)
        return buffer.array()
    }

    /** The stop for this phone: timed only for one that takes it (`phoneLink`, KEY_PHONE_LINK). */
    fun stopRequestFor(navigationId: Long, phoneLink: Int, nowMillis: Long): ByteArray =
        stopRequest(navigationId, nowMillis.takeIf { phoneLink >= PHONE_LINK_TIMED_STOP })

    /** The stop a request names, from 8 bytes or more (a later watch may add more); null for a shorter one. */
    fun readStopRequest(data: ByteArray): StopRequest? {
        if (data.size < Long.SIZE_BYTES) return null
        val buffer = ByteBuffer.wrap(data)
        val navigationId = buffer.long
        return StopRequest(navigationId, if (buffer.remaining() >= Long.SIZE_BYTES) buffer.long else null)
    }
}
