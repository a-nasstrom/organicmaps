package app.organicmaps.wear.ui

import android.content.Context
import android.view.View
import androidx.core.view.ViewCompat
import app.organicmaps.wear.R
import app.organicmaps.wear.core.WearMapNative
import app.organicmaps.wear.route.FoundWays
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.OtherWay
import app.organicmaps.wear.route.loop
import app.organicmaps.wear.route.showWhole
import kotlin.math.abs

/** Than the route: "+9 min", "−15 min". */
internal fun OtherWay.label(context: Context): String {
    val sign = if (moreMinutes > 0) {
        "+"
    } else if (moreMinutes < 0) {
        "−"
    } else {
        ""
    }
    return WearMapNative.nativeKeepSign(sign + PlaceTexts.interval(context, abs(moreMinutes)))
}

/** "Other way, 9 min longer". */
internal fun OtherWay.spoken(context: Context): String {
    val duration = PlaceTexts.interval(context, abs(moreMinutes))
    return when {
        moreMinutes > 0 -> context.getString(R.string.watch_other_way_longer, duration)
        moreMinutes < 0 -> context.getString(R.string.watch_other_way_shorter, duration)
        else -> context.getString(R.string.watch_other_way_same)
    }
}

// More round trips were found with the planned one: they are its other ways.
private val AppState.hasOtherLoops: Boolean
    get() = trails.isFound(navigator.loop) && trails.loops.orEmpty().size > 1

internal val AppState.mayShowOtherWays: Boolean
    get() = navigator.phase == Navigator.Phase.PREVIEW && (hasOtherLoops || navigator.otherWays.mayHaveWays)

/** The whole route [onMap], where they come; those of a round trip are in its list. */
internal fun AppState.showOtherWays(onMap: () -> Unit) {
    if (hasOtherLoops) {
        opensLoops = true
        return
    }
    onMap()
    navigator.otherWays.find()
}

/** They are shown whole with the route unless the user moved the map since. */
internal fun AppState.otherWaysFound(found: FoundWays, context: Context) {
    model.otherWays.set(found.bytes, found.ways.map { it.label(context) })
    if (found.ways.isNotEmpty() && model.isAreaShown) navigator.showWhole()
}

/** The card is the route's own again. */
internal fun AppState.chooseOtherWay(index: Int) {
    dropPreviews()
    clearSelection()
    navigator.otherWays.choose(index)
}

/** For the screen reader each way found is told, and an action of the [map]. */
internal class SpokenWays(private val choose: (Int) -> Unit) {
    private var told = FoundWays()
    private val actions = mutableListOf<Int>()

    fun tell(map: View, found: FoundWays) {
        if (found === told) return
        val isMore = found.ways.size > told.ways.size
        told = found
        actions.forEach { ViewCompat.removeAccessibilityAction(map, it) }
        actions.clear()
        found.ways.forEachIndexed { index, way ->
            actions +=
                ViewCompat.addAccessibilityAction(map, way.spoken(map.context)) { _, _ ->
                    choose(index)
                    true
                }
        }
        if (isMore) map.announceForAccessibility(found.ways.last().spoken(map.context))
    }
}
