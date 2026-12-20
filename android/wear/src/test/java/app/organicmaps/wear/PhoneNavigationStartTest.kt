package app.organicmaps.wear

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class PhoneNavigationStartTest {
    @Test
    fun aStartIsToldOnceUntilTheNavigationEnds() {
        val start = PhoneNavigationStart()
        assertFalse(start.update(false))
        assertTrue(start.update(true))
        // A new route of the same navigation.
        assertFalse(start.update(true))
        assertFalse(start.update(false))
        assertTrue(start.update(true))
    }

    @Test
    fun aNavigationAlreadyToldIsNotToldAgain() {
        // The service's process started anew while the phone navigates.
        assertFalse(PhoneNavigationStart(wasNavigating = true).update(true))
    }
}
