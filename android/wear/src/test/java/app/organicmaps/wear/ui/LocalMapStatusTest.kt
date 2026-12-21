package app.organicmaps.wear.ui

import app.organicmaps.wear.maps.DownloadFailure
import app.organicmaps.wear.maps.FailedDownload
import app.organicmaps.wear.maps.MapDownloads
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class LocalMapStatusTest {
    @Test
    fun aDamagedMapIsDownloadedAgainEvenWhenOutdated() {
        assertEquals(LocalMapStatus.DAMAGED, status(damaged = true))
        assertEquals(LocalMapStatus.DAMAGED, status(damaged = true, outdated = true))
    }

    @Test
    fun aDamagedFileTheCatalogDoesNotKnowIsOnlyDeleted() {
        assertEquals(LocalMapStatus.DAMAGED_UNKNOWN, status(damaged = true, known = false))
        assertEquals(LocalMapStatus.DAMAGED_UNKNOWN, status(damaged = true, known = false, outdated = true))
        // Not damaged, an old or foreign file is a map like the others.
        assertEquals(LocalMapStatus.STORED, status(known = false))
    }

    @Test
    fun anOutdatedMapIsUpdated() {
        assertEquals(LocalMapStatus.OUTDATED, status(outdated = true))
        assertEquals(LocalMapStatus.STORED, status())
    }

    @Test
    fun aMapBeingDownloadedShowsItsDownloadInItsRow() {
        assertEquals(LocalMapStatus.DOWNLOADING, status(damaged = true, outdated = true, download = downloading))
        assertEquals(LocalMapStatus.DOWNLOADING, status(download = MapDownloads.State.Checking))
        assertEquals(LocalMapStatus.FAILED, status(outdated = true, download = MapDownloads.State.Failed))
        assertEquals(LocalMapStatus.FAILED, status(damaged = true, download = MapDownloads.State.Failed))
    }

    @Test
    fun aTapStartsCancelsRetriesOrDrops() {
        assertEquals(DownloadTap.DOWNLOAD, downloadTap(null, null))
        assertEquals(DownloadTap.CANCEL, downloadTap(downloading, null))
        assertEquals(DownloadTap.CANCEL, downloadTap(MapDownloads.State.Checking, null))
        assertEquals(DownloadTap.RETRY, downloadTap(MapDownloads.State.Failed, failed(DownloadFailure.NO_NETWORK)))
        assertEquals(DownloadTap.RETRY, downloadTap(MapDownloads.State.Failed, failed(DownloadFailure.NO_SPACE)))
        assertEquals(DownloadTap.RETRY, downloadTap(MapDownloads.State.Failed, null))
        // The servers have no such file: a retry cannot help.
        assertEquals(
            DownloadTap.DISMISS,
            downloadTap(MapDownloads.State.Failed, failed(DownloadFailure.NOT_ON_SERVER, canRetry = false)),
        )
    }

    @Test
    fun onlyRunningDownloadsAreActive() {
        assertTrue(downloading.isActive())
        assertTrue(MapDownloads.State.Checking.isActive())
        assertFalse(MapDownloads.State.Failed.isActive())
        assertFalse((null as MapDownloads.State?).isActive())
    }

    @Test
    fun aFailureCodeIsTheCoresValue() {
        // wearable::map_download::Failure and MWMWatchDownloadFailure have the same values.
        assertEquals(listOf(0, 1, 2, 3, 4), DownloadFailure.entries.map { it.code })
        assertEquals(DownloadFailure.NOT_ON_SERVER, DownloadFailure.of(3))
    }

    private val downloading = MapDownloads.State.Downloading(0.4f, 1000)

    private fun failed(failure: DownloadFailure, canRetry: Boolean = true) = FailedDownload(failure, 0, canRetry)

    private fun status(
        damaged: Boolean = false,
        known: Boolean = true,
        outdated: Boolean = false,
        download: MapDownloads.State? = null,
    ) = localMapStatus(isDamaged = damaged, isKnown = known, isOutdated = outdated, download = download)
}
