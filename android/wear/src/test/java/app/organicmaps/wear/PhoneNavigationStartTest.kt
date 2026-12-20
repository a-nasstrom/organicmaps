package app.organicmaps.wear

import app.organicmaps.wear.protocol.WearNavigationMode
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class PhoneNavigationStartTest {
    @Test
    fun aNavigationIsToldOnceThroughDropsOfItsState() {
        val start = PhoneNavigationStart()
        assertFalse(start.update(0L))
        assertTrue(start.update(FIRST))
        // The phone out of reach, then back; a failed reroute keeps the key.
        assertFalse(start.update(null))
        assertFalse(start.update(FIRST))
        // The next navigation, even without the phone seen idle between.
        assertTrue(start.update(SECOND))
        assertFalse(start.update(0L))
    }

    @Test
    fun anOlderPhonesNavigationIsToldAgainAfterItEnded() {
        val start = PhoneNavigationStart()
        assertTrue(start.update(OLDER_PHONE))
        assertFalse(start.update(null))
        assertFalse(start.update(OLDER_PHONE))
        assertFalse(start.update(0L))
        assertTrue(start.update(OLDER_PHONE))
    }

    @Test
    fun aNavigationAlreadyToldIsNotToldAgain() {
        // The service's process started anew while the phone navigates.
        assertFalse(PhoneNavigationStart(told = FIRST).update(FIRST))
    }

    @Test
    fun theKeyFollowsTheModeNotTheRoute() {
        assertEquals(FIRST, phoneNavigationKey(WearNavigationMode.NAVIGATION, FIRST))
        assertEquals(OLDER_PHONE, phoneNavigationKey(WearNavigationMode.NAVIGATION, 0L))
        assertEquals(0L, phoneNavigationKey(WearNavigationMode.NORMAL, 0L))
        assertNull(phoneNavigationKey(null, FIRST))
    }

    private companion object {
        const val FIRST = 1_734_700_000_000L
        const val SECOND = 1_734_700_900_000L
    }
}
