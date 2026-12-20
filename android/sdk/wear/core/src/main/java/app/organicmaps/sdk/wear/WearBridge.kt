package app.organicmaps.sdk.wear

import app.organicmaps.wear.protocol.WearBookmarkList
import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute

/**
 * Routes navigation to Google Wear when its publisher is registered by the GMS variant.
 * All other app variants use the same no-op implementation.
 */
object WearBridge {
    private val NO_OP =
        object : WearNavigationPublisher {
            override fun publish(mode: WearNavigationMode) = Unit

            override fun publish(details: WearNavigationDetails) = Unit

            override fun invalidateDetails() = Unit

            override fun publish(route: WearRoute?) = Unit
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

    /** The navigation the watch may stop, see WearNavigationPublisher.navigationId. Main thread. */
    val navigationId: Long get() = publisher.navigationId

    /** Called once at process startup from the Google Wear module. */
    fun register(implementation: WearNavigationPublisher) {
        publisher = implementation
    }

    @JvmStatic
    fun publishNavigating(navigating: Boolean) {
        publisher.publish(if (navigating) WearNavigationMode.NAVIGATION else WearNavigationMode.NORMAL)
    }

    @JvmStatic
    fun publishDetails(details: WearNavigationDetails) {
        publisher.publish(details)
    }

    @JvmStatic
    fun invalidateDetails() {
        publisher.invalidateDetails()
    }

    @JvmStatic
    fun publishRoute(route: WearRoute?) {
        publisher.publish(route)
    }
}
