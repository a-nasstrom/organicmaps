package app.organicmaps.sdk.wear.gms

import app.organicmaps.wear.protocol.WearBookmarks
import com.google.android.gms.tasks.Task
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.WearableListenerService
import java.io.IOException

/** Answers the watch's requests for the phone's lists, also with the app closed. */
class WatchRequestService : WearableListenerService() {
    override fun onRequest(nodeId: String, path: String, data: ByteArray): Task<ByteArray> {
        val bookmarks = WatchBookmarks(this)
        return when (path) {
            WearBookmarks.PATH_LISTS -> bookmarks.lists()
            WearBookmarks.PATH_SEND -> bookmarks.send(data)
            else -> Tasks.forException(IOException("Unknown request $path"))
        }
    }
}
