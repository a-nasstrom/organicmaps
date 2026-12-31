package app.organicmaps.wear.map

import android.app.Application
import android.location.Location
import android.location.LocationManager
import android.os.Looper
import androidx.test.core.app.ApplicationProvider
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/** Positions that waited together come as one batch by their times, not each the way of a new one (PWR-19). */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class LocationBatchTest {
    private fun at(seconds: Long) = Location(LocationManager.GPS_PROVIDER).apply {
        elapsedRealtimeNanos = seconds * 1_000_000_000
        time = seconds * 1000
        latitude = 46.62 + seconds / 10_000.0
        longitude = 14.30
        accuracy = 5f
    }

    private fun seconds(locations: List<Location>) = locations.map { it.elapsedRealtimeNanos / 1_000_000_000 }

    @Test
    fun theNewestIsLast() {
        assertEquals(listOf(1L, 2L, 3L), seconds(LocationSource.inOrder(listOf(at(2), at(3), at(1)))))
    }

    @Test
    fun thePlatformsBatchComesWhole() {
        val context = ApplicationProvider.getApplicationContext<Application>()
        val manager = shadowOf(context.getSystemService(LocationManager::class.java))
        manager.setProviderEnabled(LocationManager.GPS_PROVIDER, true)
        val batches = mutableListOf<List<Long>>()
        val source = LocationSource.create(context, platformGps = true)
        source.start(LocationSource.Request.EACH) { batches += seconds(it) }
        manager.simulateLocation(LocationManager.GPS_PROVIDER, at(10), at(11), at(12))
        shadowOf(Looper.getMainLooper()).idle()
        manager.simulateLocation(LocationManager.GPS_PROVIDER, at(20))
        shadowOf(Looper.getMainLooper()).idle()
        assertEquals(listOf(listOf(10L, 11L, 12L), listOf(20L)), batches)
    }
}
