package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearNavigationMode
import app.organicmaps.wear.protocol.WearRoute
import app.organicmaps.wear.protocol.WearRouter
import com.google.android.gms.wearable.DataMap
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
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
        assertNull(WearNavigationData.readStopRequest(ByteArray(0)))
    }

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
}
