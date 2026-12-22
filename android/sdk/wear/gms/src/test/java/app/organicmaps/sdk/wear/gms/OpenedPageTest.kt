package app.organicmaps.sdk.wear.gms

import android.net.Uri
import app.organicmaps.wear.protocol.WearBookmarks
import app.organicmaps.wear.protocol.WearPages
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], manifest = Config.NONE)
class OpenedPageTest {
    @Test
    fun thePageSendsBackTheWatchsToken() {
        val uri = share().appendQueryParameter(WearPages.KEY_OPENED, TOKEN).build()
        assertTrue(WearPages.isOpened(OpenedPage.answer(uri)!!, TOKEN))
    }

    @Test
    fun aPageAnOlderWatchOpenedSendsNothing() {
        assertNull(OpenedPage.answer(share().build()))
        assertNull(OpenedPage.answer(share().appendQueryParameter(WearPages.KEY_OPENED, "").build()))
        assertNull(OpenedPage.answer(null))
    }

    private fun share() =
        Uri.parse(WearBookmarks.SHARE_URI).buildUpon().appendQueryParameter(WearBookmarks.KEY_TEXT, "here")

    private companion object {
        const val TOKEN = "1b4e28ba-2fa1-11d2-883f-0016d3cca427"
    }
}
