package app.organicmaps.wear.ui

import org.junit.Assert.assertEquals
import org.junit.Test

class LocalMapStatusTest {
    @Test
    fun aDamagedMapIsDownloadedAgainEvenWhenOutdated() {
        assertEquals(LocalMapStatus.DAMAGED, status(damaged = true))
        assertEquals(LocalMapStatus.DAMAGED, status(damaged = true, outdated = true))
    }

    @Test
    fun anOutdatedMapIsUpdated() {
        assertEquals(LocalMapStatus.OUTDATED, status(outdated = true))
        assertEquals(LocalMapStatus.STORED, status())
    }

    @Test
    fun aMapBeingDownloadedOffersNothingMore() {
        assertEquals(LocalMapStatus.STORED, status(damaged = true, outdated = true, downloading = true))
    }

    private fun status(damaged: Boolean = false, outdated: Boolean = false, downloading: Boolean = false) =
        localMapStatus(isDamaged = damaged, isOutdated = outdated, isDownloading = downloading)
}
