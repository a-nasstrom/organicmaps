package app.organicmaps.wear.ui

import app.organicmaps.wear.map.MapOuting
import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearRouter
import app.organicmaps.wear.route.Turn
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

// PhoneRoute builds Data Layer addresses with Android's Uri.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PhoneRouteTest {
    @Test
    fun thePhonesTurnsAreTheWatchsInTheCoresOrder() {
        // routing::turns::CarDirection: TurnLeft is the sixth, EnterRoundAbout the eleventh.
        val left = WearNavigationDetails(turn = 5, metersToTurn = 120.0, metersLeft = 900.0, nextStreet = "Main")
        val state = left.asState()!!
        assertEquals(Turn.LEFT, state.turn)
        assertEquals(120.0, state.metersToTurn, 0.0)
        assertEquals(900.0, state.metersLeft, 0.0)
        assertEquals("Main", state.nextStreet)
        assertEquals(Turn.ENTER_ROUNDABOUT, WearNavigationDetails(turn = 10, metersToTurn = 1.0).asState()!!.turn)
        assertEquals(Turn.NONE, WearNavigationDetails(turn = 99, metersToTurn = 1.0).asState()!!.turn)
    }

    @Test
    fun phoneGuidingIsAnOutingForTheMap() {
        val outing = MapOuting(isPhoneGuiding = true)
        assertTrue(outing.isGuided)
        assertTrue(outing.isOuting)
        assertFalse(outing.isActive)
        val recording = MapOuting(isTracking = true)
        assertFalse(recording.isGuided)
        assertTrue(recording.isOuting && recording.isActive)
        assertFalse(MapOuting().isOuting)
    }

    @Test
    fun anOlderPhoneWithoutMetersShowsNoTurn() {
        assertNull(WearNavigationDetails(turn = 5).asState())
    }

    /**
     * Which of the phone's routes the watch takes is the core's (wearable::phone_route, tested there), read by
     * WearRouter's ordinal as routing::RouterType: the order must stay the core's.
     */
    @Test
    fun thePhonesRoutersAreTheCoresInItsOrder() {
        assertEquals(
            listOf("VEHICLE" to 0, "PEDESTRIAN" to 1, "BICYCLE" to 2, "TRANSIT" to 3, "RULER" to 4),
            WearRouter.entries.map { it.name to it.ordinal },
        )
    }
}
