package app.organicmaps.sdk.wear.gms

import android.content.Context
import android.content.ContextWrapper
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.util.Log
import androidx.wear.remote.interactions.RemoteActivityHelper
import app.organicmaps.sdk.wear.WearWatchApp
import app.organicmaps.wear.protocol.WearNavigationData
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.Wearable
import java.util.concurrent.ExecutionException

/** The app on the watch, by the capability it is installed with. */
internal class WatchApp(
    context: Context,
    private val capabilityClient: CapabilityClient = Wearable.getCapabilityClient(context.applicationContext),
    private val open: (Intent, String) -> Unit = opener(context.applicationContext),
) : WearWatchApp {
    private val link = WearNavigationData.mapLink(context.packageName)

    override fun isInstalled(onAnswer: (Boolean) -> Unit) = findWatches(CapabilityClient.FILTER_ALL) { watches ->
        onAnswer(watches.isNotEmpty())
    }

    override fun openMap() {
        // RemoteActivityHelper needs it; no older phone is paired with Wear OS.
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M) return
        findWatches(CapabilityClient.FILTER_REACHABLE) { watches ->
            val intent = Intent(Intent.ACTION_VIEW, Uri.parse(link)).addCategory(Intent.CATEGORY_BROWSABLE)
            watches.forEach { open(intent, it) }
        }
    }

    private fun findWatches(filter: Int, onFound: (List<String>) -> Unit) {
        capabilityClient
            .getCapability(WearNavigationData.CAPABILITY_WATCH_APP, filter)
            .addOnSuccessListener { capability -> onFound(capability.nodes.map { it.id }) }
            .addOnFailureListener {
                // Also a phone without Wear OS.
                Log.d(TAG, "No watch is known", it)
                onFound(emptyList())
            }
    }

    private companion object {
        const val TAG = "WatchApp"

        fun opener(context: Context): (Intent, String) -> Unit {
            val helper by lazy { RemoteActivityHelper(UrgentBroadcasts(context)) }
            return { intent, watch ->
                val started = helper.startRemoteActivity(intent, watch)
                started.addListener({
                    try {
                        started.get()
                    } catch (e: ExecutionException) {
                        Log.w(TAG, "The watch does not open its map", e)
                    }
                }, Runnable::run)
            }
        }
    }
}

/**
 * RemoteActivityHelper asks the watch's companion app by a plain broadcast, and Android holds such a one for up to two
 * minutes while that app sleeps.
 */
private class UrgentBroadcasts(context: Context) : ContextWrapper(context) {
    override fun sendBroadcast(intent: Intent) = super.sendBroadcast(intent.addFlags(Intent.FLAG_RECEIVER_FOREGROUND))
}
