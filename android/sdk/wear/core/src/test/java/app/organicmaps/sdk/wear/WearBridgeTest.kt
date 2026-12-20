package app.organicmaps.sdk.wear

import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import org.junit.Assert.assertEquals
import org.junit.Test

class WearBridgeTest {
    @Test
    fun forwardsOrderedNavigationLifecycleToOnePublisher() {
        val events = mutableListOf<String>()
        val publisher = RecordingPublisher(events)
        WearBridge.register(publisher)
        WearBridge.publishNavigating(true)
        WearBridge.publishDetails(WearNavigationDetails(nextStreet = "Rue Victor Hugo"))
        WearBridge.invalidateDetails()
        WearBridge.publishNavigating(false)

        assertEquals(
            listOf("NAVIGATION", "Rue Victor Hugo", "invalidated", "NORMAL"),
            events,
        )
    }

    @Test
    fun registrationReplacesPreviousPublisher() {
        val previous = mutableListOf<String>()
        val current = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(previous))
        WearBridge.register(RecordingPublisher(current))
        WearBridge.publishNavigating(true)
        assertEquals(emptyList<String>(), previous)
        assertEquals(listOf("NAVIGATION"), current)
    }

    @Test
    fun theRouteGoesToTheRegisteredPublisher() {
        val events = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(events))
        WearBridge.publishRoute(WearRoute(floatArrayOf(1f, 2f, 3f, 4f), WearRouter.PEDESTRIAN))
        WearBridge.publishRoute(null)
        assertEquals(listOf("route 4", "route 0"), events)
    }

    @Test
    fun theWatchsStopReachesTheApp() {
        var stops = 0
        WearBridge.setNavigationStopper { ++stops }
        WearBridge.navigationStopper?.run()
        assertEquals(1, stops)
    }

    private class RecordingPublisher(private val events: MutableList<String>) : WearNavigationPublisher {
        override fun publish(mode: WearNavigationMode) {
            events += mode.name
        }

        override fun publish(details: WearNavigationDetails) {
            events += details.nextStreet.orEmpty()
        }

        override fun invalidateDetails() {
            events += "invalidated"
        }

        override fun publish(route: WearRoute?) {
            events += "route ${route?.latLons?.size ?: 0}"
        }
    }
}
