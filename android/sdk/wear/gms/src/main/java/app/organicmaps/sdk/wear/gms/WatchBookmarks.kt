package app.organicmaps.sdk.wear.gms

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Log
import app.organicmaps.sdk.wear.WearBookmarksSender
import app.organicmaps.sdk.wear.WearBridge
import app.organicmaps.wear.protocol.WearBookmarks
import app.organicmaps.wear.protocol.gms.WearBookmarksCodec
import com.google.android.gms.tasks.Task
import com.google.android.gms.tasks.TaskCompletionSource
import com.google.android.gms.wearable.Asset
import com.google.android.gms.wearable.PutDataMapRequest
import com.google.android.gms.wearable.Wearable
import java.io.File
import java.io.IOException
import java.util.concurrent.Executors
import java.util.zip.ZipFile

/** The phone's lists on the watch: those it asks for and those the user sends, as items the watch imports. */
internal class WatchBookmarks(context: Context) : WearBookmarksSender {
    private val context = context.applicationContext
    private val main = Handler(Looper.getMainLooper())

    /** The answer to the watch's [WearBookmarks.PATH_LISTS] request; any thread. */
    fun lists(): Task<ByteArray> {
        val answer = TaskCompletionSource<ByteArray>()
        main.post {
            val source = WearBridge.bookmarks
            if (source == null) {
                answer.setException(IOException("No bookmarks in this process"))
            } else {
                source.lists { lists ->
                    if (lists == null) {
                        answer.setException(IOException("The bookmarks are not read"))
                    } else {
                        answer.setResult(WearBookmarksCodec.encodeLists(lists))
                    }
                }
            }
        }
        return answer.task
    }

    /** The answer to the watch's [WearBookmarks.PATH_SEND] request; any thread. */
    fun send(request: ByteArray): Task<ByteArray> {
        val answer = TaskCompletionSource<ByteArray>()
        val id = WearBookmarksCodec.decodeSend(request)
        if (id == null) {
            answer.setResult(WearBookmarksCodec.encodeSent(false))
        } else {
            main.post { send(id) { answer.setResult(WearBookmarksCodec.encodeSent(it)) } }
        }
        return answer.task
    }

    // The KML the phone shares, unzipped: the watch reads it with the core.
    override fun send(id: Long, onDone: (Boolean) -> Unit) {
        val source = WearBridge.bookmarks ?: return onDone(false)
        source.export(id) { path ->
            if (path == null) return@export onDone(false)
            io.execute {
                val isSent =
                    try {
                        put(id, File(path))
                        true
                    } catch (e: IOException) {
                        Log.w(TAG, "The list is not sent", e)
                        false
                    }
                main.post { onDone(isSent) }
            }
        }
    }

    private fun put(id: Long, zip: File) {
        val (name, kml) =
            ZipFile(zip).use { file ->
                val entry =
                    file.entries().asSequence().firstOrNull { it.name.endsWith(KML, ignoreCase = true) }
                        ?: throw IOException("No KML in ${zip.name}")
                entry.name.substringAfterLast('/').dropLast(KML.length) to
                    file.getInputStream(entry).use { it.readBytes() }
            }
        val request = PutDataMapRequest.create("${WearBookmarks.PATH_ITEMS}/$id")
        request.dataMap.putInt(WearBookmarks.KEY_VERSION, WearBookmarks.VERSION)
        request.dataMap.putString(WearBookmarks.KEY_NAME, name)
        request.dataMap.putAsset(WearBookmarks.KEY_KML, Asset.createFromBytes(kml))
        // Sent again it is another item, so the watch takes it again.
        request.dataMap.putLong(WearBookmarks.KEY_ID, System.currentTimeMillis())
        com.google.android.gms.tasks.Tasks.await(
            Wearable.getDataClient(context).putDataItem(request.asPutDataRequest().setUrgent()),
        )
        Log.i(TAG, "The list $name is sent: ${kml.size} bytes")
    }

    companion object {
        private const val TAG = "WatchBookmarks"
        private const val KML = ".kml"
        private val io = Executors.newSingleThreadExecutor()
    }
}
