package app.organicmaps.wear.maps

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import androidx.work.Configuration
import androidx.work.NetworkType
import androidx.work.WorkInfo
import androidx.work.WorkManager
import java.util.UUID
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** "Maps over mobile data" changed while downloads wait: they follow it as the same works. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35])
class MapDownloadsNetworkTest {
    private val context = ApplicationProvider.getApplicationContext<Context>()
    private lateinit var work: WorkManager

    @Before
    fun setUp() {
        if (!WorkManager.isInitialized()) WorkManager.initialize(context, Configuration.Builder().build())
        work = WorkManager.getInstance(context)
    }

    @Test
    fun aWaitingDownloadFollowsTheSettingAndStaysTheSameWork() {
        val map = enqueue("Slovenia_East", allowsMobileData = false)
        val terrain = enqueue("terrain/N46E015", allowsMobileData = false)
        assertEquals(NetworkType.UNMETERED, info(map).constraints.requiredNetworkType)

        change(allowsMobileData = true, map, terrain)
        assertEquals(NetworkType.CONNECTED, info(map).constraints.requiredNetworkType)
        assertEquals(NetworkType.CONNECTED, info(terrain).constraints.requiredNetworkType)
        assertEquals(WorkInfo.State.ENQUEUED, info(map).state)
        assertTrue("map:Slovenia_East" in info(map).tags)

        change(allowsMobileData = false, map, terrain)
        assertEquals(NetworkType.UNMETERED, info(map).constraints.requiredNetworkType)
    }

    @Test
    fun aCancelledDownloadDoesNotComeBackWithTheSetting() {
        val map = enqueue("Slovenia_West", allowsMobileData = false)
        work.cancelWorkById(map).result.get()
        change(allowsMobileData = true, map)
        assertEquals(WorkInfo.State.CANCELLED, info(map).state)
    }

    private fun enqueue(id: String, allowsMobileData: Boolean): UUID {
        val request = downloadRequest(id, allowsMobileData)
        work.enqueue(request).result.get()
        return request.id
    }

    // The updates run one after another on the manager's thread; a last operation there waits for them.
    private fun change(allowsMobileData: Boolean, vararg works: UUID) {
        work.setNetwork(works.map(::info), allowsMobileData)
        work.cancelAllWorkByTag("none").result.get()
    }

    private fun info(id: UUID): WorkInfo = checkNotNull(work.getWorkInfoById(id).get())
}
