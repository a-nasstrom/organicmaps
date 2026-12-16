package app.organicmaps.wear

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.util.Log
import androidx.wear.remote.interactions.RemoteActivityHelper
import app.organicmaps.wear.protocol.WearHealthData
import app.organicmaps.wear.protocol.WearNavigationData
import app.organicmaps.wear.protocol.WearWorkout
import app.organicmaps.wear.protocol.gms.WearWorkoutDataMapCodec
import com.google.android.gms.wearable.Asset
import com.google.android.gms.wearable.CapabilityClient
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataItem
import com.google.android.gms.wearable.DataMap
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.PutDataMapRequest
import com.google.android.gms.wearable.PutDataRequest
import com.google.android.gms.wearable.Wearable
import java.util.concurrent.CancellationException
import java.util.concurrent.ExecutionException

/**
 * The workouts sent to the phone, which writes them to Health Connect: a watch has none for apps (its manager is null
 * on Wear OS 6). They wait in the Data Layer for a phone that is away. Main thread.
 */
internal class HealthLink(private val context: Context, private val onRefused: () -> Unit) {
    private val client = Wearable.getDataClient(context)
    private val listener =
        DataClient.OnDataChangedListener { events ->
            events.forEach { event -> readAccess(event.dataItem) }
        }

    /** Listens for the phone's answer, also for one given while the app was closed. */
    fun start() {
        client.addListener(listener, uri(WearHealthData.PATH_ACCESS), DataClient.FILTER_LITERAL)
        client.getDataItems(uri(WearHealthData.PATH_ACCESS)).addOnSuccessListener { items ->
            items.forEach(::readAccess)
            items.release()
        }
    }

    fun stop() {
        client.removeListener(listener)
    }

    /** Asks the user on the phone; told whether the phone could be reached. */
    fun ask(onAsked: (Boolean) -> Unit) {
        // An earlier refusal is not the answer to this.
        client.deleteDataItems(uri(WearHealthData.PATH_ACCESS))
        Wearable
            .getCapabilityClient(context)
            .getCapability(WearNavigationData.CAPABILITY_PHONE_APP, CapabilityClient.FILTER_REACHABLE)
            .addOnSuccessListener { capability ->
                val phone = NavigationStateSource.selectCompanion(capability.nodes)
                if (phone == null) onAsked(false) else open(phone.id, onAsked)
            }.addOnFailureListener { onAsked(false) }
    }

    fun send(workout: WearWorkout) {
        val content = DataMap()
        WearWorkoutDataMapCodec.encode(content, workout)
        val request = PutDataMapRequest.create("${WearHealthData.PATH_WORKOUTS}/${workout.startMillis}")
        request.dataMap.putInt(WearHealthData.KEY_VERSION, WearHealthData.VERSION)
        request.dataMap.putAsset(WearHealthData.KEY_WORKOUT, Asset.createFromBytes(content.toByteArray()))
        client
            .putDataItem(request.asPutDataRequest().setUrgent())
            .addOnSuccessListener { Log.i(TAG, "The workout is sent: ${workout.route.size} positions") }
            .addOnFailureListener { Log.w(TAG, "The workout is not sent", it) }
    }

    /** Turned off: what the phone has not written yet is not written. */
    fun forget() {
        client.deleteDataItems(uri(WearHealthData.PATH_WORKOUTS), DataClient.FILTER_PREFIX)
    }

    private fun open(node: String, onAsked: (Boolean) -> Unit) {
        val intent =
            Intent(Intent.ACTION_VIEW, Uri.parse(WearHealthData.ASK_URI)).addCategory(Intent.CATEGORY_BROWSABLE)
        val started = RemoteActivityHelper(context).startRemoteActivity(intent, node)
        started.addListener({
            val isOpen =
                try {
                    started.get()
                    true
                } catch (e: ExecutionException) {
                    Log.w(TAG, "The phone does not open the question", e)
                    false
                } catch (e: CancellationException) {
                    Log.w(TAG, "The phone does not open the question", e)
                    false
                }
            onAsked(isOpen)
        }, context.mainExecutor)
    }

    private fun readAccess(item: DataItem) {
        if (item.uri.path != WearHealthData.PATH_ACCESS || item.data == null) return
        val answer = DataMapItem.fromDataItem(item).dataMap
        val isKnown = answer.getInt(WearHealthData.KEY_VERSION, -1) == WearHealthData.VERSION
        if (isKnown && !answer.getBoolean(WearHealthData.KEY_ALLOWED)) onRefused()
    }

    // Of any node.
    private fun uri(path: String) = Uri.Builder().scheme(PutDataRequest.WEAR_URI_SCHEME).path(path).build()

    private companion object {
        const val TAG = "HealthLink"
    }
}
