package app.organicmaps.wear.route

import android.content.Context
import android.location.LocationManager

/** Why no position will come, and so what the app's note says and where its Continue leads. */
internal enum class LocationLack {
    /** The system asks for the access. */
    NOT_ASKED,

    /** Refused for good, the system asks no more: the app's settings. */
    REFUSED,

    /** The location is switched off for the whole watch: the watch's settings. */
    SWITCHED_OFF,
    ;

    companion object {
        /** The access first: the system asks for it with the location switched off too. Null when positions come. */
        fun of(hasAccess: Boolean, isRefused: Boolean, isSwitchedOn: Boolean): LocationLack? = when {
            !hasAccess -> if (isRefused) REFUSED else NOT_ASKED
            !isSwitchedOn -> SWITCHED_OFF
            else -> null
        }

        fun isSwitchedOn(context: Context): Boolean =
            context.getSystemService(LocationManager::class.java)?.isLocationEnabled != false
    }
}
