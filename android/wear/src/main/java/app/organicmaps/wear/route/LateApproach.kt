package app.organicmaps.wear.route

import app.organicmaps.wear.core.RouterNative

/**
 * The way from the user to a chosen start, of a route planned while their position was not known: built with the first
 * one, as it would have been with the route, which stays; the guidance waits for it. [planned] is the route that lacks
 * it, null for none. As on watchOS.
 */
internal class LateApproach(
    private val router: RouterThread,
    private val planned: () -> RouteData?,
    private val position: () -> Pair<Double, Double>?,
    private val onFound: (RouteData) -> Unit,
) {
    val isNeeded: Boolean get() = planned() != null
    private var isFinding = false

    fun find() {
        val route = planned() ?: return
        val user = position() ?: return
        if (isFinding) return
        isFinding = true
        router.run({ handle ->
            val code = RouteResult.entries[RouterNative.nativeBuildApproach(handle, user.first, user.second)]
            // Without a way found the route is followed all the same.
            if (code == RouteResult.CANCELLED) null else RouteData.of(handle)
        }) { found ->
            isFinding = false
            if (planned() !== route) {
                // Another was planned meanwhile.
                find()
            } else if (found != null) {
                onFound(found)
            }
        }
    }
}
