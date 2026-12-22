package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearPages
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class WearPagesTest {
    @Test
    fun aPageThatOpenedIsKnownByItsTokenOnly() {
        val token = "1b4e28ba-2fa1-11d2-883f-0016d3cca427"
        assertTrue(WearPages.isOpened(WearPages.opened(token), token))
        assertFalse(WearPages.isOpened(WearPages.opened("another"), token))
        assertFalse(WearPages.isOpened(ByteArray(0), token))
    }
}
