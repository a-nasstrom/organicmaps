package app.organicmaps.sdk.wear

import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import app.organicmaps.wear.protocol.isForWatch
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class WearBridgeTest {
    private val route = WearRoute(floatArrayOf(1f, 2f, 3f, 4f), WearRouter.PEDESTRIAN)

    @After
    fun tearDown() {
        // Back to no route and no navigation: the bridge is a process singleton.
        WearBridge.publishNavigating(false)
        WearBridge.publishRoute(null, isRouteOpen = false)
        WearBridge.setShowsOnWatch(false)
    }

    @Test
    fun aRunningNavigationOnFootOrByBicycleCanBeSent() {
        val events = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(events))
        WearBridge.register(WearBookmarksSender { _, onDone -> onDone(true) })
        WearBridge.publishRoute(route, isRouteOpen = true)
        WearBridge.publishNavigating(true)
        assertTrue(WearBridge.canSendRoute)
        assertTrue(WearBridge.sendRouteToWatch())
        assertEquals("NAVIGATION 4 ${WearBridge.navigationId}", events.last())

        // A car route is the phone's alone: not offered.
        WearBridge.publishRoute(WearRoute(route.latLons, WearRouter.VEHICLE), isRouteOpen = true)
        assertFalse(WearBridge.canSendRoute)
        assertFalse(WearBridge.sendRouteToWatch())
    }

    @Test
    fun withoutASendTheWatchGetsNothing() {
        val events = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(events))
        WearBridge.publishRoute(route, isRouteOpen = true)
        WearBridge.publishNavigating(true)
        WearBridge.publishDetails(WearNavigationDetails(nextStreet = "Rue Victor Hugo"))
        assertFalse(WearBridge.isSentToWatch)
        assertEquals(listOf("NORMAL 0 0", "NORMAL 0 0"), events)
    }

    @Test
    fun aSentNavigationKeepsUpdatingTheWatchUntilItEnds() {
        val events = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(events))
        assertFalse(WearBridge.sendRouteToWatch())
        WearBridge.publishRoute(route, isRouteOpen = true)
        events.clear()
        assertTrue(WearBridge.sendRouteToWatch())
        val sent = WearBridge.navigationId
        assertNotEquals(0L, sent)
        assertEquals(listOf("NORMAL 4 $sent"), events)

        events.clear()
        WearBridge.publishNavigating(true)
        WearBridge.publishDetails(WearNavigationDetails(nextStreet = "Rue Victor Hugo"))
        // A failed reroute while navigating: still the same send.
        WearBridge.publishRoute(null, isRouteOpen = true)
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertEquals(
            listOf("NAVIGATION 4 $sent", "Rue Victor Hugo", "NAVIGATION 0 $sent", "NAVIGATION 4 $sent"),
            events,
        )

        // The phone's Stop: the route goes, then the navigation, and the route is closed; the watch is cleared and the
        // next route needs a send.
        events.clear()
        WearBridge.publishRoute(null, isRouteOpen = true)
        WearBridge.publishNavigating(false)
        WearBridge.publishRoute(null, isRouteOpen = false)
        assertEquals(listOf("NAVIGATION 0 $sent", "NORMAL 0 $sent", "NORMAL 0 0"), events)
        assertFalse(WearBridge.isSentToWatch)
        WearBridge.publishRoute(route, isRouteOpen = true)
        WearBridge.publishNavigating(true)
        assertEquals(listOf("NORMAL 0 0", "NORMAL 0 0"), events.takeLast(2))
    }

    @Test
    fun aRouteClosedInItsPlanningEndsTheSend() {
        val events = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(events))
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertTrue(WearBridge.sendRouteToWatch())
        // Other points before the start: the same route, sent.
        WearBridge.publishRoute(null, isRouteOpen = true)
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertTrue(WearBridge.isSentToWatch)
        // Closed without a navigation: the next one needs a send.
        WearBridge.publishRoute(null, isRouteOpen = false)
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertFalse(WearBridge.isSentToWatch)
        assertEquals("NORMAL 0 0", events.last())
    }

    /** Only routes on foot and by bicycle reach the watch: the others cannot be sent (C10). */
    @Test
    fun onlyRoutesOnFootAndByBicycleAreSent() {
        val events = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(events))
        for (router in listOf(WearRouter.VEHICLE, WearRouter.TRANSIT, WearRouter.RULER)) {
            WearBridge.publishRoute(WearRoute(route.latLons, router), isRouteOpen = true)
            assertFalse(WearBridge.sendRouteToWatch())
        }
        WearBridge.publishRoute(WearRoute(route.latLons, WearRouter.BICYCLE), isRouteOpen = true)
        assertTrue(WearBridge.sendRouteToWatch())
        // Another way of travel chosen after the send ends it: neither the route nor its guidance goes out (review 4,
        // P2-10), and the next route on foot or by bicycle needs a new send.
        WearBridge.publishRoute(WearRoute(route.latLons, WearRouter.VEHICLE), isRouteOpen = true)
        WearBridge.publishNavigating(true)
        WearBridge.publishDetails(WearNavigationDetails(nextStreet = "Autobahn"))
        assertFalse(WearBridge.isSentToWatch)
        assertEquals(listOf("NORMAL 0 0", "NORMAL 0 0"), events.takeLast(2))
        WearBridge.publishRoute(WearRoute(route.latLons, WearRouter.BICYCLE), isRouteOpen = true)
        assertFalse(WearBridge.isSentToWatch)
    }

    /** With the switch the start of a navigation is a send, and nothing else is. */
    @Test
    fun theSwitchSendsTheStartOfANavigation() {
        val events = watched()
        WearBridge.setShowsOnWatch(true)
        // Planning sends nothing.
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertEquals(listOf("NORMAL 0 0"), events)
        WearBridge.publishNavigating(true)
        val first = WearBridge.navigationId
        assertEquals(listOf("NAVIGATION 4 $first by switch", "open"), events.drop(1))

        // Told again, a reroute, a failed one too: no start.
        events.clear()
        WearBridge.publishNavigating(true)
        WearBridge.publishRoute(null, isRouteOpen = true)
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertEquals(first, WearBridge.navigationId)
        assertFalse("open" in events)

        // Planned again: nothing on the watch, then the next start is another send.
        WearBridge.publishNavigating(false)
        assertEquals("NORMAL 0 0", events.last())
        WearBridge.publishNavigating(true)
        assertTrue(WearBridge.navigationId > first)
        assertEquals(listOf("NAVIGATION 4 ${WearBridge.navigationId} by switch", "open"), events.takeLast(2))
    }

    /** The route of a followed track may come after its navigation began. */
    @Test
    fun theSwitchWaitsForTheRoute() {
        val events = watched()
        WearBridge.setShowsOnWatch(true)
        WearBridge.publishNavigating(true)
        assertEquals(listOf("NORMAL 0 0"), events)
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertEquals(listOf("NAVIGATION 4 ${WearBridge.navigationId} by switch", "open"), events.drop(1))
    }

    @Test
    fun withoutTheSwitchOrByCarTheStartIsNoSend() {
        val events = watched()
        WearBridge.publishRoute(route, isRouteOpen = true)
        WearBridge.publishNavigating(true)
        assertFalse(WearBridge.isSentToWatch)
        WearBridge.publishNavigating(false)
        WearBridge.setShowsOnWatch(true)
        WearBridge.publishRoute(WearRoute(route.latLons, WearRouter.VEHICLE), isRouteOpen = true)
        WearBridge.publishNavigating(true)
        assertFalse(WearBridge.isSentToWatch)
        assertFalse("open" in events)
    }

    @Test
    fun turnedOnDuringANavigationTheSwitchSendsIt() {
        val events = watched()
        WearBridge.publishRoute(route, isRouteOpen = true)
        WearBridge.publishNavigating(true)
        WearBridge.setShowsOnWatch(true)
        val sent = WearBridge.navigationId
        assertEquals(listOf("NAVIGATION 4 $sent by switch", "open"), events.takeLast(2))
        // Off, it stays till its end; on again it is the same navigation, maybe hidden on the watch.
        WearBridge.setShowsOnWatch(false)
        assertEquals(sent, WearBridge.navigationId)
        WearBridge.setShowsOnWatch(true)
        assertEquals(sent, WearBridge.navigationId)
        WearBridge.publishNavigating(false)
        assertFalse(WearBridge.isSentToWatch)
    }

    /** "Send to watch" stays the user's own with the switch too; the start after it is a send of the switch. */
    @Test
    fun aRouteSentByHandIsSentAnewAtItsStart() {
        val events = watched()
        WearBridge.setShowsOnWatch(true)
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertTrue(WearBridge.sendRouteToWatch())
        val byHand = WearBridge.navigationId
        assertEquals("NORMAL 4 $byHand", events.last())
        WearBridge.publishNavigating(true)
        val atStart = WearBridge.navigationId
        assertTrue(atStart > byHand)
        assertEquals(listOf("NAVIGATION 4 $atStart by switch", "open"), events.takeLast(2))
        // By hand during it: asked about as any, and no start follows.
        assertTrue(WearBridge.sendRouteToWatch())
        assertEquals("NAVIGATION 4 ${WearBridge.navigationId}", events.last())
        WearBridge.publishRoute(route, isRouteOpen = true)
        assertEquals("NAVIGATION 4 ${WearBridge.navigationId}", events.last())
    }

    // What the watch gets, its map being opened too.
    private fun watched(): MutableList<String> {
        val events = mutableListOf<String>()
        WearBridge.register(RecordingPublisher(events))
        WearBridge.register(
            object : WearWatchApp {
                override fun isInstalled(onAnswer: (Boolean) -> Unit) = onAnswer(true)

                override fun openMap() {
                    events += "open"
                }
            },
        )
        return events
    }

    /** The phone's mirror of the watch core's rule (wearable::phone_route): the same routing::RouterType numbers. */
    @Test
    fun theRuleOfWhatTheWatchTakesIsTheCores() {
        assertEquals(
            listOf("VEHICLE" to 0, "PEDESTRIAN" to 1, "BICYCLE" to 2, "TRANSIT" to 3, "RULER" to 4),
            WearRouter.entries.map { it.name to it.ordinal },
        )
        assertEquals(listOf(1, 2), WearRouter.entries.filter { it.isForWatch }.map { it.ordinal })
    }

    @Test
    fun theWatchsStopReachesTheApp() {
        var stops = 0
        WearBridge.setNavigationStopper { ++stops }
        WearBridge.navigationStopper?.run()
        assertEquals(1, stops)
    }

    private class RecordingPublisher(private val events: MutableList<String>) : WearNavigationPublisher {
        override fun publish(mode: WearNavigationMode, route: WearRoute?, navigationId: Long, isAutomatic: Boolean) {
            val sender = if (isAutomatic) " by switch" else ""
            events += "${mode.name} ${route?.latLons?.size ?: 0} $navigationId$sender"
        }

        override fun publish(details: WearNavigationDetails) {
            events += details.nextStreet.orEmpty()
        }

        override fun invalidateDetails() {
            events += "invalidated"
        }
    }
}
