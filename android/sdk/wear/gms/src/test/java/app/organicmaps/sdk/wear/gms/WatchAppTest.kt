package app.organicmaps.sdk.wear.gms

import android.content.Context
import android.content.Intent
import androidx.wear.remote.interactions.RemoteActivityHelper
import app.organicmaps.wear.protocol.WearNavigationData
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.CapabilityInfo
import com.google.android.gms.wearable.Node
import com.google.android.gms.wearable.NodeClient
import com.google.android.gms.wearable.Wearable
import java.io.IOException
import java.util.concurrent.TimeUnit
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.ArgumentMatchers.any
import org.mockito.Mockito.mock
import org.mockito.Mockito.mockStatic
import org.mockito.Mockito.`when`
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import org.robolectric.shadows.ShadowLooper

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], manifest = Config.NONE)
class WatchAppTest {
    private val client = mock(CapabilityClient::class.java)
    private val opened = mutableListOf<Pair<Intent, String>>()
    private val app =
        WatchApp(RuntimeEnvironment.getApplication(), client) { intent, watch -> opened += intent to watch }

    /** The switch is there also while the watch is away; its map is opened only in reach. */
    @Test
    fun aWatchOutOfReachStillHasTheApp() {
        watches(CapabilityClient.FILTER_ALL, "near", "away")
        watches(CapabilityClient.FILTER_REACHABLE, "near")
        assertTrue(isInstalled())
        app.openMap()
        ShadowLooper.idleMainLooper()
        assertEquals(listOf("near"), opened.map { it.second })
        val intent = opened.single().first
        assertEquals(Intent.ACTION_VIEW, intent.action)
        assertTrue(intent.hasCategory(Intent.CATEGORY_BROWSABLE))
        assertEquals(
            WearNavigationData.mapLink(RuntimeEnvironment.getApplication().packageName),
            intent.dataString,
        )
    }

    /** The companion app mostly sleeps when a navigation starts: a plain broadcast would wait for it to wake. */
    @Test
    fun theCompanionAppIsAskedAtOnce() {
        watches(CapabilityClient.FILTER_REACHABLE, "near")
        val nodes = mock(NodeClient::class.java)
        `when`(nodes.getCompanionPackageForNode("near")).thenReturn(Tasks.forResult("companion"))
        val application = RuntimeEnvironment.getApplication()
        mockStatic(Wearable::class.java).use { wearable ->
            wearable.`when`<NodeClient> { Wearable.getNodeClient(any<Context>()) }.thenReturn(nodes)
            WatchApp(application, client).openMap()
            ShadowLooper.idleMainLooper()
        }
        // Sent from the helper's own thread.
        val sent = shadowOf(application).broadcastIntents
        val giveUpAt = System.nanoTime() + TimeUnit.SECONDS.toNanos(10)
        while (sent.isEmpty() && System.nanoTime() < giveUpAt) Thread.sleep(10)
        val asked = sent.single()
        assertEquals("companion", asked.`package`)
        assertEquals(
            WearNavigationData.mapLink(application.packageName),
            RemoteActivityHelper.getTargetIntent(asked)?.dataString,
        )
        assertTrue(asked.flags and Intent.FLAG_RECEIVER_FOREGROUND != 0)
    }

    @Test
    fun noWatchNoSwitch() {
        watches(CapabilityClient.FILTER_ALL)
        assertFalse(isInstalled())
        // Without Wear OS on the phone.
        `when`(client.getCapability(WearNavigationData.CAPABILITY_WATCH_APP, CapabilityClient.FILTER_ALL))
            .thenReturn(Tasks.forException(IOException()))
        assertFalse(isInstalled())
    }

    private fun isInstalled(): Boolean {
        var answer: Boolean? = null
        app.isInstalled { answer = it }
        ShadowLooper.idleMainLooper()
        return answer!!
    }

    private fun watches(filter: Int, vararg ids: String) {
        val nodes =
            ids.mapTo(mutableSetOf()) { id ->
                mock(Node::class.java).also { `when`(it.id).thenReturn(id) }
            }
        val info = mock(CapabilityInfo::class.java)
        `when`(info.nodes).thenReturn(nodes)
        `when`(client.getCapability(WearNavigationData.CAPABILITY_WATCH_APP, filter)).thenReturn(Tasks.forResult(info))
    }
}
