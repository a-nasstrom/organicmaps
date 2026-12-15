package app.organicmaps.wear.maps

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.LifecycleOwner
import androidx.work.Constraints
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.WorkInfo
import androidx.work.WorkManager
import androidx.work.workDataOf
import java.util.UUID

/**
 * The maps being downloaded, as MapDownloader's states on watchOS: one unique work per map (MapDownloadWorker), so a
 * map is never downloaded twice at once, and downloads go on after the app is closed.
 */
internal class MapDownloads(context: Context) {
    sealed interface State {
        data class Downloading(val progress: Float) : State

        data object Checking : State

        data object Failed : State
    }

    private val work = WorkManager.getInstance(context)

    /** By map id: being downloaded, checked, or failed in this session. */
    var states by mutableStateOf<Map<String, State>>(emptyMap())
        private set

    /** A map or a terrain block downloaded and checked, in its directory: to register. */
    var onDownloaded: ((String) -> Unit)? = null

    /** Downloads started or ended. */
    var onChanged: (() -> Unit)? = null

    // Downloads seen going on in this session: their end is news, an old end is not.
    private val seenActive = HashSet<UUID>()
    private val handled = HashSet<UUID>()

    fun observe(owner: LifecycleOwner) {
        work.getWorkInfosByTagLiveData(TAG).observe(owner, ::update)
    }

    /** A map, unless it is being downloaded; again when it failed. */
    fun download(id: String, allowsMobileData: Boolean) {
        val state = states[id]
        if (state != null && state != State.Failed) return
        val request =
            OneTimeWorkRequestBuilder<MapDownloadWorker>()
                .setInputData(
                    workDataOf(MapDownloadWorker.KEY_ID to id, MapDownloadWorker.KEY_MOBILE_DATA to allowsMobileData),
                ).setConstraints(
                    Constraints
                        .Builder()
                        .setRequiredNetworkType(if (allowsMobileData) NetworkType.CONNECTED else NetworkType.UNMETERED)
                        .build(),
                ).addTag(TAG)
                .addTag(ID_TAG + id)
                .build()
        states = states + (id to State.Downloading(0f))
        work.enqueueUniqueWork(WORK_PREFIX + id, ExistingWorkPolicy.REPLACE, request)
        onChanged?.invoke()
    }

    fun cancel(id: String) {
        states = states - id
        work.cancelUniqueWork(WORK_PREFIX + id)
        onChanged?.invoke()
    }

    private fun update(infos: List<WorkInfo>) {
        val next = HashMap<String, State>()
        for (info in infos) {
            val id = info.tags.firstOrNull { it.startsWith(ID_TAG) }?.removePrefix(ID_TAG) ?: continue
            when (info.state) {
                WorkInfo.State.ENQUEUED, WorkInfo.State.RUNNING, WorkInfo.State.BLOCKED -> {
                    seenActive.add(info.id)
                    next[id] =
                        if (info.progress.getBoolean(MapDownloadWorker.KEY_CHECKING, false)) {
                            State.Checking
                        } else {
                            State.Downloading(info.progress.getFloat(MapDownloadWorker.KEY_PROGRESS, 0f))
                        }
                }

                WorkInfo.State.FAILED -> if (info.id in seenActive) next.putIfAbsent(id, State.Failed)

                WorkInfo.State.SUCCEEDED ->
                    if (info.id in seenActive && handled.add(info.id)) onDownloaded?.invoke(id)

                WorkInfo.State.CANCELLED -> Unit
            }
        }
        val changed = next.keys != states.keys
        states = next
        if (changed) onChanged?.invoke()
    }

    private companion object {
        const val TAG = "map"
        const val ID_TAG = "map:"
        const val WORK_PREFIX = "map-download:"
    }
}

/** A map on the watch: its file name without the extension, and the file's size. */
internal data class LocalMap(val id: String, val sizeBytes: Long)
