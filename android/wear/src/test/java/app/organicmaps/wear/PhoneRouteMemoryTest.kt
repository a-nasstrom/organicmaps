package app.organicmaps.wear

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.organicmaps.wear.protocol.WearNavigationMode
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PhoneRouteMemoryTest {
    private val prefs =
        ApplicationProvider
            .getApplicationContext<Context>()
            .getSharedPreferences(PhoneRouteMemory.PREFS, Context.MODE_PRIVATE)

    @Test
    fun aSentRouteArrivesOnceThroughDropsOfThePhonesState() {
        val memory = PhoneRouteMemory(prefs)
        // Nothing sent: an older phone that sends without the user's word too.
        assertFalse(memory.arrived(phoneRouteKey(WearNavigationMode.NAVIGATION, 0L), hasRoute = true))
        assertFalse(memory.arrived(SENT, hasRoute = false))
        assertTrue(memory.arrived(SENT, hasRoute = true))
        // Out of reach for a while, then back; a failed reroute keeps the id.
        assertFalse(memory.arrived(null, hasRoute = false))
        assertFalse(memory.arrived(SENT, hasRoute = true))
        // Relaunched: still taken in.
        assertFalse(PhoneRouteMemory(prefs).arrived(SENT, hasRoute = true))
        // The next send arrives, also without the phone seen idle between.
        assertTrue(memory.arrived(SENT + 1, hasRoute = true))
        assertFalse(memory.arrived(0L, hasRoute = false))
        assertTrue(memory.arrived(SENT + 1, hasRoute = true))
    }

    @Test
    fun aHideHoldsAcrossARelaunchUntilThePhoneEndsIt() {
        val memory = PhoneRouteMemory(prefs)
        memory.arrived(SENT, hasRoute = true)
        memory.hide(SENT)
        assertTrue(PhoneRouteMemory(prefs).isHidden(SENT))
        memory.arrived(null, hasRoute = false)
        assertTrue(memory.isHidden(SENT))
        assertFalse(memory.isHidden(SENT + 1))
        memory.arrived(0L, hasRoute = false)
        assertFalse(memory.isHidden(SENT))
    }

    @Test
    fun theKeyIsWhatWasSent() {
        assertEquals(SENT, phoneRouteKey(WearNavigationMode.NAVIGATION, SENT))
        assertEquals(SENT, phoneRouteKey(WearNavigationMode.NORMAL, SENT))
        assertEquals(0L, phoneRouteKey(WearNavigationMode.NORMAL, 0L))
        assertNull(phoneRouteKey(null, SENT))
    }

    @Test
    fun aBusyWatchIsAskedFirst() {
        assertTrue(showsAtOnce())
        assertFalse(showsAtOnce(hasOwnRoute = true))
        // A free recording: no route, but a workout.
        assertFalse(showsAtOnce(isWorkoutRunning = true))
        assertFalse(showsAtOnce(hasDirection = true))
        assertFalse(showsAtOnce(isMapShown = false))
    }

    @Test
    fun aRouteSentByTheSwitchNeverAsks() {
        assertEquals(AutomaticArrival.SHOWN, automaticArrival(isBusy = false, isMapShown = true))
        assertEquals(AutomaticArrival.SHOWN_ON_MAP, automaticArrival(isBusy = false, isMapShown = false))
        assertEquals(AutomaticArrival.MENU_ONLY, automaticArrival(isBusy = true, isMapShown = true))
        assertEquals(AutomaticArrival.MENU_ONLY, automaticArrival(isBusy = true, isMapShown = false))
    }

    @Test
    fun aTakenRouteIsBackWithItsLine() {
        assertTrue(isPhoneRouteOnMap(isTaken = true, hasLine = true, isNavigating = false))
        // Planned again on the phone.
        assertFalse(isPhoneRouteOnMap(isTaken = true, hasLine = false, isNavigating = false))
        // Lost on the way: still guided by the phone.
        assertTrue(isPhoneRouteOnMap(isTaken = true, hasLine = false, isNavigating = true))
        assertFalse(isPhoneRouteOnMap(isTaken = false, hasLine = true, isNavigating = true))
    }

    private fun showsAtOnce(
        hasOwnRoute: Boolean = false,
        isWorkoutRunning: Boolean = false,
        hasDirection: Boolean = false,
        isMapShown: Boolean = true,
    ) = showsPhoneRouteAtOnce(hasOwnRoute, isWorkoutRunning, hasDirection, isMapShown)

    private companion object {
        const val SENT = 1_734_700_000_000L
    }
}
