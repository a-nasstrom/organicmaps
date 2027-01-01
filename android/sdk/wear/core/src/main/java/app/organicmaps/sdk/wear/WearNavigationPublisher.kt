package app.organicmaps.sdk.wear

import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute

/** Phone-side port for the state the watch shows and transient navigation details. */
interface WearNavigationPublisher {
    /**
     * The state item at once: the mode, the route planned or followed (null when none is sent) and the id of what was
     * sent (WearNavigationData.KEY_NAVIGATION_ID, 0 without it), by the switch or by the user (KEY_AUTOMATIC).
     */
    fun publish(mode: WearNavigationMode, route: WearRoute?, navigationId: Long, isAutomatic: Boolean)

    fun publish(details: WearNavigationDetails)

    /** Stop redistributing instructions whose GPS/routing source is no longer valid. */
    fun invalidateDetails()
}
