package app.organicmaps.wear.ui

import app.organicmaps.wear.maps.DownloadAnswer
import app.organicmaps.wear.maps.DownloadFailure
import app.organicmaps.wear.maps.MapDownloads
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The rows' rules are the core's (wearable::map_download, tested in maps_catalog_tests.cpp); here the codes that cross
 * the bridge, which must be the core's values, as MWMWatchMapsCatalog.h's on watchOS.
 */
class LocalMapStatusTest {
    @Test
    fun theRowsCodesAreTheCoresValues() {
        assertEquals(
            listOf("STORED", "OUTDATED", "DAMAGED", "DAMAGED_UNKNOWN", "DOWNLOADING", "CHECKING", "FAILED", "WAITING"),
            MapRow.entries.map { it.name },
        )
        assertEquals(listOf("NONE", "DOWNLOAD", "CANCEL", "DISMISS", "ASK_DELETE"), RowTap.entries.map { it.name })
        assertEquals(RowTap.ASK_DELETE, RowTap.of(4))
        assertEquals(MapRow.CHECKING, MapRow.of(5))
    }

    @Test
    fun aDownloadsStateIsTheCoresCode() {
        assertEquals(0, (null as MapDownloads.State?).code())
        assertEquals(1, MapDownloads.State.Downloading(0.4f, 1000).code())
        assertEquals(2, MapDownloads.State.Checking.code())
        assertEquals(3, MapDownloads.State.Failed.code())
        // Going on without a network it may use: wearable::map_download::DownloadState::Waiting.
        assertEquals(4, MapDownloads.State.Downloading(0.4f, 1000, waitingKey = "watch_download_waiting_wifi").code())
    }

    @Test
    fun onlyRunningDownloadsAreActive() {
        assertTrue(MapDownloads.State.Downloading(0.4f, 1000).isActive())
        assertTrue(MapDownloads.State.Downloading(0.4f, 1000, waitingKey = "watch_download_waiting_wifi").isActive())
        assertTrue(MapDownloads.State.Checking.isActive())
        assertFalse(MapDownloads.State.Failed.isActive())
        assertFalse((null as MapDownloads.State?).isActive())
    }

    // Finished or failed under the question, it is gone from there.
    @Test
    fun onlyARunningDownloadIsAskedAbout() {
        val asked = Cancelling("Austria_Carinthia", "Carinthia")
        fun isAsked(state: MapDownloads.State) = asked.isGoingOn(mapOf(asked.id to state))
        assertTrue(isAsked(MapDownloads.State.Downloading(0.4f, 1000)))
        assertTrue(isAsked(MapDownloads.State.Downloading(0.4f, 1000, waitingKey = "watch_download_waiting_wifi")))
        assertFalse(isAsked(MapDownloads.State.Checking))
        assertFalse(isAsked(MapDownloads.State.Failed))
        assertFalse(asked.isGoingOn(mapOf("Slovenia_East" to MapDownloads.State.Downloading(0.4f, 1000))))
    }

    @Test
    fun failureAndAnswerCodesAreTheCoresValues() {
        assertEquals(listOf(0, 1, 2, 3, 4), DownloadFailure.entries.map { it.code })
        assertEquals(DownloadFailure.NOT_ON_SERVER, DownloadFailure.of(3))
        assertEquals(listOf("FAILS", "FROM_START", "CONTINUES", "RESTART"), DownloadAnswer.entries.map { it.name })
    }
}
