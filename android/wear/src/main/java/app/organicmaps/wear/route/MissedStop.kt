package app.organicmaps.wear.route

import android.location.Location
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.metersBetween
import java.util.UUID

/**
 * Whether to ask about the next stop of the [Navigator], passed by and left behind (wearable::MissedStop): the map's
 * card asks to skip it until answered or until the user goes back to it. One for the app's life, as the [Guide].
 */
internal class MissedStop(private val navigator: Navigator) {
    /** The stop asked about, and how far it is, straight. */
    data class Asked(val stop: Navigator.Point, val meters: Double) {
        val id: UUID get() = stop.id
    }

    var asked by mutableStateOf<Asked?>(null)
        private set

    // The core's, made at the first guided position; 0 before.
    private var rule = 0L

    /** It stands, seen or not: also while the route on without the stop is being built. */
    val isAsked: Boolean get() = rule != 0L && RouterNative.nativeMissedIsAsked(rule)

    /** A position while guided; true when the question comes with it. */
    fun onPosition(state: NavigationState, location: Location): Boolean {
        if (rule == 0L) rule = RouterNative.nativeMissedCreate()
        val stop = navigator.stops.firstOrNull()?.takeIf { navigator.canRemoveStop }
        return RouterNative.nativeMissedOnPosition(
            rule,
            location.latitude,
            location.longitude,
            location.accuracy.toDouble(),
            stop?.lat ?: Double.NaN,
            stop?.lon ?: Double.NaN,
            state.metersToStop ?: Double.NaN,
            state.rebuilds,
        )
    }

    /** Until the user answers nothing of the way back to the stop is told. */
    fun mutes(notice: Notice): Boolean = rule != 0L && RouterNative.nativeMissedMutes(rule, notice.ordinal)

    /** The card's words at a position; [isHidden]: the answer is being carried out. */
    fun show(location: Location, isHidden: Boolean) {
        val stop = navigator.stops.firstOrNull()?.takeIf { !isHidden && isAsked }
        asked = stop?.let { Asked(it, metersBetween(location.latitude, location.longitude, it.lat, it.lon)) }
    }

    fun hide() {
        asked = null
    }

    /** The user does not want to be asked about this stop. */
    fun close() {
        if (rule != 0L) RouterNative.nativeMissedClose(rule)
        asked = null
    }

    /** Another route, by the user. */
    fun reset() {
        if (rule != 0L) RouterNative.nativeMissedReset(rule)
        asked = null
    }
}
