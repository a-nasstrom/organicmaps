package app.organicmaps.wear

import android.content.Context
import android.net.Uri
import android.util.Log
import app.organicmaps.wear.protocol.WearHealthData
import app.organicmaps.wear.protocol.WearWorkout
import app.organicmaps.wear.protocol.gms.WearWorkoutDataMapCodec
import com.google.android.gms.wearable.Asset
import com.google.android.gms.wearable.DataClient
import com.google.android.gms.wearable.DataItem
import com.google.android.gms.wearable.DataMap
import com.google.android.gms.wearable.DataMapItem
import com.google.android.gms.wearable.PutDataMapRequest
import com.google.android.gms.wearable.PutDataRequest
import com.google.android.gms.wearable.Wearable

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
        PhoneLink(context).open(Uri.parse(WearHealthData.ASK_URI), onAsked)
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

    /** Deleted on the watch: not written if it still waits, deleted from the health data if it was written. */
    fun delete(startMillis: Long) {
        client.deleteDataItems(uri("${WearHealthData.PATH_WORKOUTS}/$startMillis"))
        val request = PutDataMapRequest.create("${WearHealthData.PATH_DELETED}/$startMillis")
        request.dataMap.putInt(WearHealthData.KEY_VERSION, WearHealthData.VERSION)
        request.dataMap.putLong(WearHealthData.KEY_START, startMillis)
        client
            .putDataItem(request.asPutDataRequest().setUrgent())
            .addOnSuccessListener { Log.i(TAG, "The deletion is sent") }
            .addOnFailureListener { Log.w(TAG, "The deletion is not sent", it) }
    }

    /** Turned off: what the phone has not written yet is not written. */
    fun forget() {
        // Not the deletions (PATH_DELETED shares the prefix without the slash): they still go (review 2 R3-13).
        client.deleteDataItems(uri("${WearHealthData.PATH_WORKOUTS}/"), DataClient.FILTER_PREFIX)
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
