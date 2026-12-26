package app.organicmaps.wear.route

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class LocationLackTest {
    private fun lack(hasAccess: Boolean, isRefused: Boolean, isSwitchedOn: Boolean) =
        LocationLack.of(hasAccess, isRefused, isSwitchedOn)

    @Test
    fun nothingLacksWithTheAccessAndTheLocationOn() =
        assertNull(lack(hasAccess = true, isRefused = false, isSwitchedOn = true))

    @Test
    fun theLocationSwitchedOffIsToldWithTheAccess() =
        assertEquals(LocationLack.SWITCHED_OFF, lack(hasAccess = true, isRefused = false, isSwitchedOn = false))

    // An answer kept from before the access was given in the settings says nothing any more.
    @Test
    fun anOldRefusalDoesNotCountWithTheAccess() {
        assertNull(lack(hasAccess = true, isRefused = true, isSwitchedOn = true))
        assertEquals(LocationLack.SWITCHED_OFF, lack(hasAccess = true, isRefused = true, isSwitchedOn = false))
    }

    @Test
    fun theAccessComesFirst() {
        for (isOn in listOf(true, false)) {
            assertEquals(LocationLack.NOT_ASKED, lack(hasAccess = false, isRefused = false, isSwitchedOn = isOn))
            assertEquals(LocationLack.REFUSED, lack(hasAccess = false, isRefused = true, isSwitchedOn = isOn))
        }
    }
}
