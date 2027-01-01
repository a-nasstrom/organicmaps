package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import com.google.android.gms.wearable.DataMap
import java.nio.ByteBuffer
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class WearNavigationDataMapCodecTest {
    @Test
    fun roundTripNavigation() {
        val dataMap = DataMap()
        WearNavigationDataMapCodec.encode(dataMap, WearNavigationMode.NAVIGATION)

        assertEquals(WearNavigationMode.NAVIGATION, WearNavigationDataMapCodec.decode(dataMap))
    }

    @Test
    fun roundTripNormal() {
        val dataMap = DataMap()
        WearNavigationDataMapCodec.encode(dataMap, WearNavigationMode.NORMAL)

        assertEquals(WearNavigationMode.NORMAL, WearNavigationDataMapCodec.decode(dataMap))
    }

    @Test
    fun theNavigationIdTravelsWithTheState() {
        val dataMap = DataMap()
        WearNavigationDataMapCodec.encode(dataMap, WearNavigationMode.NAVIGATION, navigationId = 1_734_700_000_000L)
        assertEquals(1_734_700_000_000L, WearNavigationDataMapCodec.decodeNavigationId(dataMap))

        val older = DataMap()
        WearNavigationDataMapCodec.encode(older, WearNavigationMode.NAVIGATION)
        assertEquals(0L, WearNavigationDataMapCodec.decodeNavigationId(older))
    }

    @Test
    fun aStopNamesItsNavigation() {
        val request = WearNavigationData.stopRequest(1_734_700_000_000L, 1_734_700_600_000L)
        assertEquals(
            WearNavigationData.StopRequest(1_734_700_000_000L, 1_734_700_600_000L),
            WearNavigationData.readStopRequest(request),
        )
        assertNull(WearNavigationData.readStopRequest(ByteArray(4)))
    }

    @Test
    fun aStopTalksToPhonesOfEveryVersion() {
        val id = 1_734_700_000_000L
        val now = 1_734_700_600_000L
        // A phone that publishes no link (an older one) reads exactly 8 bytes: the new watch sends it those.
        val toOlderPhone = WearNavigationData.stopRequestFor(id, phoneLink = 1, nowMillis = now)
        assertEquals(Long.SIZE_BYTES, toOlderPhone.size)
        assertEquals(id, olderPhonesDecoder(toOlderPhone))
        // A phone that takes the time gets it.
        val toNewPhone = WearNavigationData.stopRequestFor(id, WearNavigationData.PHONE_LINK_TIMED_STOP, now)
        assertEquals(WearNavigationData.StopRequest(id, now), WearNavigationData.readStopRequest(toNewPhone))
        // An older watch's 8 bytes on a new phone: untimed, in time.
        val fromOlderWatch = WearNavigationData.readStopRequest(toOlderPhone)
        assertEquals(WearNavigationData.StopRequest(id, null), fromOlderWatch)
        assertTrue(fromOlderWatch!!.isInTime(now + 3_600_000))
        // A later watch may add bytes: the phone reads what it knows.
        val longer = ByteBuffer.allocate(24).putLong(id).putLong(now).putLong(7).array()
        assertEquals(WearNavigationData.StopRequest(id, now), WearNavigationData.readStopRequest(longer))
    }

    @Test
    fun theNewPhoneTellsItTakesTimedStops() {
        val sent = DataMap()
        WearNavigationDataMapCodec.encode(sent, WearNavigationMode.NAVIGATION, navigationId = 1_734_700_000_000L)
        assertEquals(WearNavigationData.PHONE_LINK_TIMED_STOP, WearNavigationDataMapCodec.decodePhoneLink(sent))
        // An older phone writes no such key.
        val older = DataMap()
        older.putInt(WearNavigationData.KEY_VERSION, WearNavigationData.VERSION)
        older.putString(WearNavigationData.KEY_MODE, "NAVIGATION")
        older.putLong(WearNavigationData.KEY_NAVIGATION_ID, 1_734_700_000_000L)
        assertEquals(1, WearNavigationDataMapCodec.decodePhoneLink(older))
    }

    // The stop decoder of the phone app before the timed stop (WearNavigationData.stopRequestId).
    private fun olderPhonesDecoder(data: ByteArray): Long? =
        if (data.size == Long.SIZE_BYTES) ByteBuffer.wrap(data).long else null

    @Test
    fun encodeUsesStableSchema() {
        val normalDataMap = DataMap()
        WearNavigationDataMapCodec.encode(normalDataMap, WearNavigationMode.NORMAL)

        assertEquals(WearNavigationData.VERSION, normalDataMap.getInt("version", -1))
        assertEquals("NORMAL", normalDataMap.getString("mode"))

        val navigationDataMap = DataMap()
        WearNavigationDataMapCodec.encode(navigationDataMap, WearNavigationMode.NAVIGATION)

        assertEquals(WearNavigationData.VERSION, navigationDataMap.getInt("version", -1))
        assertEquals("NAVIGATION", navigationDataMap.getString("mode"))
    }

    @Test
    fun versionMismatchReturnsNull() {
        assertNull(WearNavigationDataMapCodec.decode(dataMap(999, "NAVIGATION")))
    }

    @Test
    fun missingVersionReturnsNull() {
        val dataMap = DataMap()
        dataMap.putString(WearNavigationData.KEY_MODE, "NAVIGATION")

        assertNull(WearNavigationDataMapCodec.decode(dataMap))
    }

    @Test
    fun missingModeReturnsNull() {
        val dataMap = DataMap()
        dataMap.putInt(WearNavigationData.KEY_VERSION, WearNavigationData.VERSION)

        assertNull(WearNavigationDataMapCodec.decode(dataMap))
    }

    @Test
    fun unknownModeReturnsNull() {
        assertNull(WearNavigationDataMapCodec.decode(dataMap(WearNavigationData.VERSION, "BOGUS")))
    }

    @Test
    fun unknownFieldIsIgnored() {
        val dataMap = dataMap(WearNavigationData.VERSION, "NAVIGATION")
        dataMap.putBoolean("unknown", true)

        assertEquals(WearNavigationMode.NAVIGATION, WearNavigationDataMapCodec.decode(dataMap))
    }

    private fun dataMap(version: Int, mode: String) = DataMap().apply {
        putInt(WearNavigationData.KEY_VERSION, version)
        putString(WearNavigationData.KEY_MODE, mode)
    }

    @Test
    fun theRouteRidesOnTheStateItem() {
        val route = WearRoute(floatArrayOf(42.5f, 1.5f, 42.51f, 1.53f), WearRouter.PEDESTRIAN)
        val dataMap = DataMap()
        WearNavigationDataMapCodec.encode(dataMap, WearNavigationMode.NAVIGATION, route)

        assertEquals(WearNavigationMode.NAVIGATION, WearNavigationDataMapCodec.decode(dataMap))
        assertEquals(route, WearNavigationDataMapCodec.decodeRoute(dataMap))
    }

    @Test
    fun noRouteWithoutOneOrWithOnePoint() {
        val dataMap = DataMap()
        WearNavigationDataMapCodec.encode(dataMap, WearNavigationMode.NORMAL)
        assertNull(WearNavigationDataMapCodec.decodeRoute(dataMap))

        WearNavigationDataMapCodec.encode(
            dataMap,
            WearNavigationMode.NORMAL,
            WearRoute(floatArrayOf(1f, 2f), WearRouter.RULER),
        )
        assertNull(WearNavigationDataMapCodec.decodeRoute(dataMap))
    }

    @Test
    fun theRouteSaysWhereItGoes() {
        val dataMap = DataMap()
        val route = WearRoute(floatArrayOf(46.6f, 14.3f, 46.61f, 14.3f), WearRouter.PEDESTRIAN, "Klagenfurter Hütte")
        WearNavigationDataMapCodec.encode(dataMap, WearNavigationMode.NORMAL, route, 1L)
        assertEquals("Klagenfurter Hütte", WearNavigationDataMapCodec.decodeRoute(dataMap)?.destination)

        // An older phone names none; a newer watch shows the length alone.
        dataMap.remove(WearNavigationData.KEY_DESTINATION)
        assertNull(WearNavigationDataMapCodec.decodeRoute(dataMap)?.destination)
    }

    @Test
    fun theRouteKnowsItsLength() {
        // A hundredth of a degree of latitude, twice: some 2.2 km.
        val route = WearRoute(floatArrayOf(46.6f, 14.3f, 46.61f, 14.3f, 46.62f, 14.3f), WearRouter.PEDESTRIAN)
        assertEquals(2_224.0, route.meters, 5.0)
    }

    @Test
    fun aSendIsAskedAboutOnlyWhileItIsRecent() {
        val sent = 1_766_400_000_000L
        assertTrue(WearNavigationData.isRecentSend(sent, sent + 5_000))
        assertTrue(WearNavigationData.isRecentSend(sent, sent + WearNavigationData.SEND_ASKED_MS))
        // Read as the app opens minutes later, or by a second watch the item reached late: no question.
        assertFalse(WearNavigationData.isRecentSend(sent, sent + WearNavigationData.SEND_ASKED_MS + 1))
        // A watch clock behind the phone's.
        assertTrue(WearNavigationData.isRecentSend(sent, sent - 30_000))
        // Nothing sent, or an older phone that sends without the user's word.
        assertFalse(WearNavigationData.isRecentSend(0L, sent))
    }

    @Test
    fun aSentRouteIsThePhonesStateOnlyWhileThePhoneSaysSo() {
        val seen = 1_766_400_000_000L

        fun after(millis: Long) = WearNavigationData.sentRoute(seen, seen + millis)
        assertEquals(WearNavigationData.SentRoute.CURRENT, after(0))
        assertEquals(WearNavigationData.SentRoute.CURRENT, after(WearNavigationData.SEND_CURRENT_MS))
        // Silent for more than an hour: not shown by itself, still in the menu.
        assertEquals(WearNavigationData.SentRoute.MENU_ONLY, after(WearNavigationData.SEND_CURRENT_MS + 1))
        assertEquals(WearNavigationData.SentRoute.MENU_ONLY, after(WearNavigationData.SEND_KEPT_MS))
        assertEquals(WearNavigationData.SentRoute.GONE, after(WearNavigationData.SEND_KEPT_MS + 1))
        // A watch clock behind the phone's.
        assertEquals(WearNavigationData.SentRoute.CURRENT, after(-30_000))
        // Two renewals missed and one held back by the system for half an hour do not end it.
        assertTrue(2 * WearNavigationData.SEND_RENEW_MS + 30 * 60_000L < WearNavigationData.SEND_CURRENT_MS)
    }

    @Test
    fun theStateSaysWhoSentIt() {
        val bySwitch = DataMap()
        WearNavigationDataMapCodec.encode(bySwitch, WearNavigationMode.NAVIGATION, null, 7L, isAutomatic = true)
        assertTrue(WearNavigationDataMapCodec.decodeAutomatic(bySwitch))
        // By the user, as from an older phone: no key at all, so the item is the same as before.
        val byUser = DataMap()
        WearNavigationDataMapCodec.encode(byUser, WearNavigationMode.NAVIGATION, null, 7L)
        assertFalse(WearNavigationDataMapCodec.decodeAutomatic(byUser))
        assertFalse(byUser.containsKey(WearNavigationData.KEY_AUTOMATIC))
        // An older watch reads the rest as of any send.
        assertEquals(WearNavigationMode.NAVIGATION, WearNavigationDataMapCodec.decode(bySwitch))
        assertEquals(7L, WearNavigationDataMapCodec.decodeNavigationId(bySwitch))
    }

    @Test
    fun thePhoneSaysWhenItsSendLasted() {
        val dataMap = DataMap()
        WearNavigationDataMapCodec.encode(dataMap, WearNavigationMode.NAVIGATION, null, 7L, 9_000L)
        assertEquals(9_000L, WearNavigationDataMapCodec.decodeSeenAt(dataMap))
        // An older phone writes no time: the send's own counts.
        dataMap.remove(WearNavigationData.KEY_SEEN_AT)
        assertEquals(7L, WearNavigationDataMapCodec.decodeSeenAt(dataMap))
        // Unsent there is none: the same item again is no change to send.
        val unsent = DataMap()
        WearNavigationDataMapCodec.encode(unsent, WearNavigationMode.NORMAL, seenAtMillis = 9_000L)
        assertFalse(unsent.containsKey(WearNavigationData.KEY_SEEN_AT))
    }
}
