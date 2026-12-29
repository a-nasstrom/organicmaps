package app.organicmaps.wear.core

/**
 * The ends of a planned route (wearable/route_ends.hpp): WearDraftJni.cpp, as MWMWatchRouteEnds on watchOS. Routes and
 * points are the bytes of RoutePoints.kt, a point not known or not there is empty.
 */
internal object RouteEndsNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** The rows of the list for the end (RouteEnd's ordinal), see EndRow.readAll. */
    @JvmStatic
    external fun nativeRows(end: Int, route: ByteArray, user: ByteArray, canLocate: Boolean): ByteArray

    /** The route with its end chosen (EndChoice's ordinal). */
    @JvmStatic
    external fun nativeSet(route: ByteArray, end: Int, choice: Int, picked: ByteArray, user: ByteArray): ByteArray

    /** The other way round; empty when there is nothing to turn. */
    @JvmStatic
    external fun nativeReversed(route: ByteArray, user: ByteArray): ByteArray

    /** So near to each other that there is no way between them to speak of. */
    @JvmStatic
    external fun nativeIsSamePlace(lat: Double, lon: Double, otherLat: Double, otherLon: Double): Boolean
}
