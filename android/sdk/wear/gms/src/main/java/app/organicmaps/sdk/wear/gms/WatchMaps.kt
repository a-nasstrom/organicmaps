package app.organicmaps.sdk.wear.gms

import android.content.Context
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Log
import app.organicmaps.sdk.wear.WearBridge
import app.organicmaps.wear.protocol.WearMaps
import app.organicmaps.wear.protocol.gms.WearMapsCodec
import com.google.android.gms.tasks.Task
import com.google.android.gms.tasks.TaskCompletionSource
import com.google.android.gms.wearable.Wearable
import java.io.File
import java.io.IOException

/** The phone's maps on the watch: the list it asks for and the files, each over a channel of its own. */
internal class WatchMaps(context: Context) {
    private val context = context.applicationContext
    private val main = Handler(Looper.getMainLooper())

    /** The answer to the watch's [WearMaps.PATH_LIST] request; any thread. */
    fun list(): Task<ByteArray> {
        val answer = TaskCompletionSource<ByteArray>()
        main.post {
            val source = WearBridge.maps
            if (source == null) {
                answer.setException(IOException("No maps in this process"))
            } else {
                source.maps { maps ->
                    if (maps == null) {
                        answer.setException(IOException("The maps are not read"))
                    } else {
                        answer.setResult(WearMapsCodec.encodeList(maps.map { it.map }))
                    }
                }
            }
        }
        return answer.task
    }

    /** The answer to [WearMaps.PATH_SEND]: the files go to the watch that asked; any thread. */
    fun send(watch: String, request: ByteArray): Task<ByteArray> {
        val answer = TaskCompletionSource<ByteArray>()
        val ids = WearMapsCodec.decodeSend(request)?.toSet()
        val source = WearBridge.maps
        if (ids.isNullOrEmpty() || source == null) {
            answer.setResult(WearMapsCodec.encodeSent(false))
            return answer.task
        }
        main.post {
            source.maps { maps ->
                val files = maps.orEmpty().filter { it.map.id in ids }
                files.forEach { sendFile(watch, it.map.id, File(it.path)) }
                answer.setResult(WearMapsCodec.encodeSent(files.isNotEmpty()))
            }
        }
        return answer.task
    }

    // As the iPhone transfers a map's file; the watch takes it when it is whole.
    private fun sendFile(watch: String, id: String, file: File) {
        val channels = Wearable.getChannelClient(context)
        channels
            .openChannel(watch, WearMaps.PATH_FILE + id)
            .continueWithTask { opened -> channels.sendFile(opened.result, Uri.fromFile(file)) }
            .addOnSuccessListener { Log.i(TAG, "Sending the map $id: ${file.length()} bytes") }
            .addOnFailureListener { Log.w(TAG, "The map $id is not sent", it) }
    }

    private companion object {
        const val TAG = "WatchMaps"
    }
}
