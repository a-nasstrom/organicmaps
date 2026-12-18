package app.organicmaps.wear.library

import app.organicmaps.wear.protocol.WearBookmarkList
import app.organicmaps.wear.protocol.WearPhoneMap
import app.organicmaps.wear.protocol.gms.WearBookmarksCodec
import app.organicmaps.wear.protocol.gms.WearMapsCodec
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

// The Data Layer's DataMap needs the Android runtime: here with Robolectric.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class PhoneListsCodecTest {
    @Test
    fun theListsAreReadAsTheyWereWritten() {
        val lists = listOf(WearBookmarkList(1, "Hike", 3, 2), WearBookmarkList(Long.MAX_VALUE, "", 0, 0))
        assertEquals(lists, WearBookmarksCodec.decodeLists(WearBookmarksCodec.encodeLists(lists)))
        assertEquals(
            emptyList<WearBookmarkList>(),
            WearBookmarksCodec.decodeLists(WearBookmarksCodec.encodeLists(emptyList())),
        )
    }

    @Test
    fun theRequestAndItsAnswer() {
        assertEquals(42L, WearBookmarksCodec.decodeSend(WearBookmarksCodec.encodeSend(42)))
        assertTrue(WearBookmarksCodec.decodeSent(WearBookmarksCodec.encodeSent(true)))
        assertFalse(WearBookmarksCodec.decodeSent(WearBookmarksCodec.encodeSent(false)))
    }

    @Test
    fun anotherVersionOrNoMessageIsNotRead() {
        assertNull(WearBookmarksCodec.decodeSend(ByteArray(0)))
        assertNull(WearBookmarksCodec.decodeLists(WearBookmarksCodec.encodeSent(true)))
        assertFalse(WearBookmarksCodec.decodeSent(ByteArray(0)))
    }

    @Test
    fun thePhonesMapsAndTheRequestForThem() {
        val maps = listOf(WearPhoneMap("Andorra", "Andorra", 3_649_672, 261_110), WearPhoneMap("World", "", 0, 0))
        assertEquals(maps, WearMapsCodec.decodeList(WearMapsCodec.encodeList(maps)))
        assertEquals(
            listOf("Andorra", "Liechtenstein"),
            WearMapsCodec.decodeSend(WearMapsCodec.encodeSend(listOf("Andorra", "Liechtenstein"))),
        )
        assertTrue(WearMapsCodec.decodeSent(WearMapsCodec.encodeSent(true)))
        assertNull(WearMapsCodec.decodeList(WearBookmarksCodec.encodeSent(true)))
    }
}
