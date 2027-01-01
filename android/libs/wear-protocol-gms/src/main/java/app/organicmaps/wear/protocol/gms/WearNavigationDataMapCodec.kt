package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import com.google.android.gms.wearable.DataMap

/** Encodes and decodes the persistent Wear navigation mode using the DataMap format. */
object WearNavigationDataMapCodec {
    /** `seenAtMillis` is the phone's time now, written only with a send (WearNavigationData.KEY_SEEN_AT). */
    fun encode(
        dataMap: DataMap,
        mode: WearNavigationMode,
        route: WearRoute? = null,
        navigationId: Long = 0L,
        seenAtMillis: Long = navigationId,
        isAutomatic: Boolean = false,
    ) {
        dataMap.putInt(WearNavigationData.KEY_VERSION, WearNavigationData.VERSION)
        dataMap.putString(WearNavigationData.KEY_MODE, mode.name)
        if (navigationId != 0L) {
            dataMap.putLong(WearNavigationData.KEY_NAVIGATION_ID, navigationId)
            dataMap.putInt(WearNavigationData.KEY_PHONE_LINK, WearNavigationData.PHONE_LINK_TIMED_STOP)
            dataMap.putLong(WearNavigationData.KEY_SEEN_AT, seenAtMillis)
            if (isAutomatic) dataMap.putBoolean(WearNavigationData.KEY_AUTOMATIC, true)
        }
        if (route != null) {
            dataMap.putFloatArray(WearNavigationData.KEY_ROUTE, route.latLons)
            dataMap.putString(WearNavigationData.KEY_ROUTER, route.router.name)
            route.destination?.let { dataMap.putString(WearNavigationData.KEY_DESTINATION, it) }
        }
    }

    /** The phone's navigation (WearNavigationData.KEY_NAVIGATION_ID); 0 without one or from an older phone. */
    fun decodeNavigationId(dataMap: DataMap): Long {
        if (dataMap.getInt(WearNavigationData.KEY_VERSION, -1) != WearNavigationData.VERSION) return 0L
        return dataMap.getLong(WearNavigationData.KEY_NAVIGATION_ID, 0L)
    }

    /** Sent by the phone's switch, not by the user's tap (WearNavigationData.KEY_AUTOMATIC). */
    fun decodeAutomatic(dataMap: DataMap): Boolean = dataMap.getBoolean(WearNavigationData.KEY_AUTOMATIC, false)

    /** When the phone last said its send lasts (WearNavigationData.KEY_SEEN_AT); an older phone: the send's time. */
    fun decodeSeenAt(dataMap: DataMap): Long =
        dataMap.getLong(WearNavigationData.KEY_SEEN_AT, decodeNavigationId(dataMap))

    /** What the phone's side of the link knows (WearNavigationData.KEY_PHONE_LINK); 1 from an older phone. */
    fun decodePhoneLink(dataMap: DataMap): Int = dataMap.getInt(WearNavigationData.KEY_PHONE_LINK, 1)

    /** The phone's route on the state item; null without one or from another version. */
    fun decodeRoute(dataMap: DataMap): WearRoute? {
        if (dataMap.getInt(WearNavigationData.KEY_VERSION, -1) != WearNavigationData.VERSION) return null
        val latLons = dataMap.getFloatArray(WearNavigationData.KEY_ROUTE)?.takeIf { it.size >= 4 } ?: return null
        val router =
            WearRouter.entries.find { it.name == dataMap.getString(WearNavigationData.KEY_ROUTER) }
                ?: WearRouter.VEHICLE
        return WearRoute(latLons, router, dataMap.getString(WearNavigationData.KEY_DESTINATION))
    }

    /**
     * Returns null when the peer protocol version differs or the payload is malformed, so an
     * incompatible peer degrades to no navigation state.
     */
    fun decode(dataMap: DataMap): WearNavigationMode? {
        if (dataMap.getInt(WearNavigationData.KEY_VERSION, -1) != WearNavigationData.VERSION) {
            return null
        }

        val modeName = dataMap.getString(WearNavigationData.KEY_MODE) ?: return null
        return WearNavigationMode.entries.find { it.name == modeName }
    }
}
