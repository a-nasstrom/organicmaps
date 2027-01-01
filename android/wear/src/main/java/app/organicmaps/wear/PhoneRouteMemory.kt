package app.organicmaps.wear

import android.content.SharedPreferences
import androidx.core.content.edit
import app.organicmaps.wear.protocol.WearNavigationMode

/**
 * What the phone sent as the watch tells it apart: its id (WearNavigationData.KEY_NAVIGATION_ID), 0 when nothing is
 * sent (an older phone, which sends without the user's word, counts as nothing), null when that is not known (the
 * phone out of reach, its state unreadable). A sent navigation whose route is lost for a while keeps its id.
 */
internal fun phoneRouteKey(mode: WearNavigationMode?, navigationId: Long): Long? =
    if (mode == null) null else navigationId

/**
 * Whether a route the phone sent may be shown at once: only when the watch neither guides its own route nor records a
 * workout nor shows the direction to a point, and nothing is over the map; otherwise the user is asked first.
 */
internal fun showsPhoneRouteAtOnce(
    hasOwnRoute: Boolean,
    isWorkoutRunning: Boolean,
    hasDirection: Boolean,
    isMapShown: Boolean,
): Boolean = !hasOwnRoute && !isWorkoutRunning && !hasDirection && isMapShown

/** What becomes of a route the phone's switch "Show on watch" sent: never a question nor a tap. */
internal enum class AutomaticArrival { SHOWN, SHOWN_ON_MAP, MENU_ONLY }

/**
 * Nothing the user does on the watch is touched: then the route is in the menu only, also after that ends. A screen
 * over the map is not in the way: the route is there when the user is back on the map. As
 * AppModel.automaticPhoneRouteArrived on watchOS.
 */
internal fun automaticArrival(isBusy: Boolean, isMapShown: Boolean): AutomaticArrival = when {
    isBusy -> AutomaticArrival.MENU_ONLY
    isMapShown -> AutomaticArrival.SHOWN
    else -> AutomaticArrival.SHOWN_ON_MAP
}

/**
 * Whether the phone's route the watch took is on its map now. Taken, it stays so until the send ends, the user hides it
 * or something replaces it; planned again on the phone, it has no line for a while: then there is nothing to show, and
 * it is back with the line. The navigation goes on without one: a route lost on the way is looked for again.
 */
internal fun isPhoneRouteOnMap(isTaken: Boolean, hasLine: Boolean, isNavigating: Boolean): Boolean =
    isTaken && (hasLine || isNavigating)

/**
 * The routes the phone sent, as the watch took them, kept across launches: the one taken in last (an arrival is taken
 * in once, not again after a drop of the phone's state or a relaunch) and the one the user hid (not shown again by
 * itself until the phone's navigation ends). Main thread.
 */
internal class PhoneRouteMemory(private val prefs: SharedPreferences) {
    /** True once for a route the phone sent that the watch has not taken in yet; it needs the route itself. */
    fun arrived(key: Long?, hasRoute: Boolean): Boolean {
        key ?: return false
        if (key == 0L) {
            prefs.edit {
                remove(KEY_SEEN)
                remove(KEY_HIDDEN)
            }
            return false
        }
        if (!hasRoute || key == prefs.getLong(KEY_SEEN, 0L)) return false
        prefs.edit { putLong(KEY_SEEN, key) }
        return true
    }

    fun hide(key: Long?) {
        if (key != null && key != 0L) prefs.edit { putLong(KEY_HIDDEN, key) }
    }

    fun isHidden(key: Long?): Boolean = key != null && key != 0L && prefs.getLong(KEY_HIDDEN, 0L) == key

    companion object {
        const val PREFS = "phone_route"
        private const val KEY_SEEN = "seen"
        private const val KEY_HIDDEN = "hidden"
    }
}
