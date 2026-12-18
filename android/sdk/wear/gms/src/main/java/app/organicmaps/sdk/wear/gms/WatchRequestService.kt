package app.organicmaps.sdk.wear.gms

import app.organicmaps.wear.protocol.WearBookmarks
import app.organicmaps.wear.protocol.WearMaps
import com.google.android.gms.tasks.Task
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.WearableListenerService
import java.io.IOException

/** Answers the watch's requests for the phone's lists and maps, also with the app closed. */
class WatchRequestService : WearableListenerService() {
    override fun onRequest(nodeId: String, path: String, data: ByteArray): Task<ByteArray> = when (path) {
        WearBookmarks.PATH_LISTS -> WatchBookmarks(this).lists()
        WearBookmarks.PATH_SEND -> WatchBookmarks(this).send(data)
        WearMaps.PATH_LIST -> WatchMaps(this).list()
        WearMaps.PATH_SEND -> WatchMaps(this).send(nodeId, data)
        else -> Tasks.forException(IOException("Unknown request $path"))
    }
}
