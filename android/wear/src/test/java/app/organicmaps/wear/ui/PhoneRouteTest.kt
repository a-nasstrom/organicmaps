package app.organicmaps.wear.ui

import app.organicmaps.wear.PhoneRoute
import app.organicmaps.wear.protocol.WearNavigationDetails
import app.organicmaps.wear.protocol.WearRouter
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.Turn
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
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
    fun anOlderPhoneWithoutMetersShowsNoTurn() {
        assertNull(WearNavigationDetails(turn = 5).asState())
    }

    @Test
    fun thePhonesRulerIsFollowedOnFootItsCarRouteNot() {
        assertNull(PhoneRoute.type(WearRouter.VEHICLE))
        assertEquals(RouteType.BICYCLE, PhoneRoute.type(WearRouter.BICYCLE))
        assertEquals(RouteType.TRANSIT, PhoneRoute.type(WearRouter.TRANSIT))
        assertEquals(RouteType.PEDESTRIAN, PhoneRoute.type(WearRouter.RULER))
        // Its car route's turns are still told in full near them, with the phone's guidance.
        assertEquals(400.0, PhoneRoute.closeTurnMeters(WearRouter.VEHICLE), 0.0)
        assertEquals(60.0, PhoneRoute.closeTurnMeters(WearRouter.PEDESTRIAN), 0.0)
    }
}
