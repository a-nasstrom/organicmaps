package app.organicmaps.sdk.wear

import app.organicmaps.wear.protocol.WearBookmarkList
import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.isForWatch

/**
 * Routes navigation to Google Wear when its publisher is registered by the GMS variant.
 * All other app variants use the same no-op implementation.
 */
object WearBridge {
    private val NO_OP =
        object : WearNavigationPublisher {
            override fun publish(mode: WearNavigationMode, route: WearRoute?, navigationId: Long) = Unit

            override fun publish(details: WearNavigationDetails) = Unit

            override fun invalidateDetails() = Unit
        }

    @Volatile private var publisher: WearNavigationPublisher = NO_OP

    /** The phone's lists, registered by the app; null in a process without it. */
    @Volatile
    var bookmarks: WearBookmarksSource? = null
        private set

    @Volatile private var sender: WearBookmarksSender? = null

    /** The phone's maps, registered by the app; null in a process without it. */
    @Volatile
    var maps: WearMapsSource? = null
        private set

    fun register(source: WearMapsSource) {
        maps = source
    }

    /** The app's side: what the watch may import. */
    fun register(source: WearBookmarksSource) {
        bookmarks = source
    }

    /** The Google Wear module's side: sending a list to the watch. */
    fun register(implementation: WearBookmarksSender) {
        sender = implementation
    }

    /** Whether this variant has the link to the watch, to show "Send to watch". */
    @JvmStatic
    val canSendToWatch: Boolean get() = sender != null

    /** Told on the main thread whether the list is on its way. */
    @JvmStatic
    fun sendToWatch(id: Long, onDone: (Boolean) -> Unit) {
        sender?.send(id, onDone) ?: onDone(false)
    }

    /** The app's side: ends the phone's navigation when the watch asks; null in a process without it. */
    @Volatile
    var navigationStopper: Runnable? = null
        private set

    /** Runs on the main thread. */
    @JvmStatic
    fun setNavigationStopper(stopper: Runnable) {
        navigationStopper = stopper
    }

    /** Called once at process startup from the Google Wear module. */
    fun register(implementation: WearNavigationPublisher) {
        publisher = implementation
    }

    // The phone's route and navigation reach the watch only after the user's "Send to watch" (the owner's decision
    // B3), from it until the route is closed on the phone or its way of travel becomes one the watches do not take: a
    // reroute, a failed one too, or other points keep it; the next route needs a new send. Main thread.
    private var navigating = false
    private var route: WearRoute? = null

    /** What was sent, by the time of the send: the watch names it in a stop; 0 when nothing is sent. Main thread. */
    var navigationId = 0L
        private set

    @JvmStatic
    val isSentToWatch: Boolean get() = navigationId != 0L

    /**
     * "Send to watch" is offered, in the route preview and during the navigation: the variant has the link to the watch
     * and the route goes on foot or by bicycle.
     */
    @JvmStatic
    val canSendRoute: Boolean get() = canSendToWatch && route != null

    /** The user's "Send to watch": the route planned or followed goes to the watch; false without a route. */
    @JvmStatic
    fun sendRouteToWatch(): Boolean {
        if (route == null) return false
        navigationId = System.currentTimeMillis()
        publishState()
        return true
    }

    @JvmStatic
    fun publishNavigating(navigating: Boolean) {
        this.navigating = navigating
        publishState()
    }

    @JvmStatic
    fun publishDetails(details: WearNavigationDetails) {
        if (isSentToWatch) publisher.publish(details)
    }

    @JvmStatic
    fun invalidateDetails() {
        publisher.invalidateDetails()
    }

    /**
     * The route planned or followed, null while there is none; `isRouteOpen` false once the route is closed. Only a
     * route on foot or by bicycle reaches the watch: another ends the send, as closing the route does, so that neither
     * it nor its guidance goes out.
     */
    @JvmStatic
    fun publishRoute(route: WearRoute?, isRouteOpen: Boolean) {
        val isForWatch = route == null || route.router.isForWatch
        this.route = route.takeIf { isForWatch }
        if (!isRouteOpen || !isForWatch) navigationId = 0L
        publishState()
    }

    // Unsent, the watch is told there is nothing: also what a killed session left there is cleared.
    private fun publishState() {
        if (isSentToWatch) {
            val mode = if (navigating) WearNavigationMode.NAVIGATION else WearNavigationMode.NORMAL
            publisher.publish(mode, route, navigationId)
        } else {
            publisher.publish(WearNavigationMode.NORMAL, null, 0L)
        }
    }
}
