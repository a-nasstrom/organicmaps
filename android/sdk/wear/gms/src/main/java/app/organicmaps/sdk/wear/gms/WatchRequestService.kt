package app.organicmaps.sdk.wear.gms

import android.os.Handler
import android.os.Looper
import app.organicmaps.sdk.wear.WearBridge
import app.organicmaps.wear.protocol.WearBookmarks
import app.organicmaps.wear.protocol.WearMaps
import app.organicmaps.wear.protocol.WearNavigationData
import com.google.android.gms.tasks.Task
import com.google.android.gms.tasks.TaskCompletionSource
import com.google.android.gms.tasks.Tasks
import com.google.android.gms.wearable.WearableListenerService
import java.io.IOException

/**
 * Answers the watch's requests for the phone's lists and maps and its stop of the navigation, also with the app
 * closed.
 */
class WatchRequestService : WearableListenerService() {
    override fun onRequest(nodeId: String, path: String, data: ByteArray): Task<ByteArray> = when (path) {
        WearBookmarks.PATH_LISTS -> WatchBookmarks(this).lists()
        WearBookmarks.PATH_SEND -> WatchBookmarks(this).send(data)
        WearMaps.PATH_LIST -> WatchMaps(this).list()
        WearMaps.PATH_SEND -> WatchMaps(this).send(nodeId, data)
        WearNavigationData.PATH_STOP_NAVIGATION -> stopNavigation(WearBridge.navigationStopper)
        else -> Tasks.forException(IOException("Unknown request $path"))
    }

    internal companion object {
        /** The phone's navigation ends on the main thread, as by its own Stop; answered once it has. */
        fun stopNavigation(stopper: Runnable?): Task<ByteArray> {
            stopper ?: return Tasks.forException(IOException("No navigation in this process"))
            val answer = TaskCompletionSource<ByteArray>()
            Handler(Looper.getMainLooper()).post {
                stopper.run()
                answer.setResult(ByteArray(0))
            }
            return answer.task
        }
    }
}
