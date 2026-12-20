package app.organicmaps.sdk.wear

import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute

/** Phone-side port for persistent mode and transient navigation details. */
interface WearNavigationPublisher {
    fun publish(mode: WearNavigationMode)

    fun publish(details: WearNavigationDetails)

    /** Stop redistributing instructions whose GPS/routing source is no longer valid. */
    fun invalidateDetails()

    /** The route planned or followed, null when there is none; shown on the watch's map when asked for. */
    fun publish(route: WearRoute?)

    /** The navigation as the watch names it in a stop (WearNavigationData.KEY_NAVIGATION_ID); 0 without one. */
    val navigationId: Long get() = 0L
}
