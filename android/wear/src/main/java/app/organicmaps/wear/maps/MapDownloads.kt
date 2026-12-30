package app.organicmaps.wear.maps

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.LifecycleOwner
import androidx.work.BackoffPolicy
import androidx.work.Constraints
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequest
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.WorkInfo
import androidx.work.WorkManager
import androidx.work.WorkRequest
import androidx.work.workDataOf
import app.organicmaps.wear.core.CatalogNative
import app.organicmaps.wear.core.WearCore
import java.util.UUID
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

/**
 * The maps being downloaded, as MapDownloader's states on watchOS: one unique work per map (MapDownloadWorker), so a
 * map is never downloaded twice at once, and downloads go on after the app is closed. A failed one keeps why it failed
 * (`failures`); one that did not fit is failed before it starts ([refuse]).
 */
internal class MapDownloads(private val context: Context) {
    sealed interface State {
        /**
         * `remainingBytes` to download, 0 before the worker tells. Waiting: going on, but with no network it may use
         * (the core's state), told by the string of `waitingKey`; it continues by itself when there is one again.
         */
        data class Downloading(
            val progress: Float,
            val remainingBytes: Long = 0,
            val waitingKey: String? = null,
            /** Of the whole file, 0 when not known yet. */
            val sizeBytes: Long = 0,
        ) : State {
            val isWaiting: Boolean get() = waitingKey != null
        }

        data object Checking : State

        data object Failed : State
    }

    private val work = WorkManager.getInstance(context)

    /** By map id: being downloaded, checked, or failed in this session. */
    var states by mutableStateOf<Map<String, State>>(emptyMap())
        private set

    /** Why each failed download failed. */
    var failures by mutableStateOf<Map<String, FailedDownload>>(emptyMap())
        private set

    /** A map or a terrain block downloaded and checked, in its directory: to register. */
    var onDownloaded: ((String) -> Unit)? = null

    /** Downloads started or ended. */
    var onChanged: (() -> Unit)? = null

    // Downloads seen going on in this session: their end is news, an old end is not.
    private val seenActive = HashSet<UUID>()
    private val handled = HashSet<UUID>()

    // Failed works the user dismissed, and the work of each failed map.
    private val dismissed = HashSet<UUID>()
    private val failedWork = HashMap<String, UUID>()

    // Downloads that did not fit, never started.
    private var refused = mapOf<String, FailedDownload>()

    // Downloads interrupted before the app was closed: their kept partial files are offered to continue.
    private var interrupted = mapOf<String, FailedDownload>()
    private var scanned = false

    // Partial files are found through the core: off the main thread, the answer on it.
    private val files = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())

    // The sizes of downloads started here, until their workers tell what is left.
    private val sizes = HashMap<String, Long>()

    // The last answer of the work manager, to merge refusals into.
    private var infos = emptyList<WorkInfo>()

    // The networks with internet and whether each is metered, as the work's constraint sees them (CONNECTED, or
    // UNMETERED without mobile data): the phone's Bluetooth link too, which the worker falls back to without a fast
    // network. Without one the work waits, and its row says so (the full run's A3; review 9: not over Bluetooth).
    private val connectivity = context.getSystemService(ConnectivityManager::class.java)
    private val networks = HashMap<Network, Boolean>()

    /** Maps and terrain over mobile data too. The downloads going on follow it at once, those that wait too. */
    var allowsMobileData = true
        set(value) {
            if (field == value) return
            field = value
            work.setNetwork(infos, value)
            hasNetwork = hasUsableNetwork()
            showNetwork()
        }
    private var hasNetwork = isUsable(connectivity?.activeNetwork?.let { connectivity.getNetworkCapabilities(it) })

    private val networkCallback =
        object : ConnectivityManager.NetworkCallback() {
            override fun onCapabilitiesChanged(network: Network, capabilities: NetworkCapabilities) {
                val isMetered = !capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED)
                main.post {
                    networks[network] = isMetered
                    updateNetwork()
                }
            }

            override fun onLost(network: Network) {
                main.post {
                    networks.remove(network)
                    updateNetwork()
                }
            }
        }

    init {
        val request =
            NetworkRequest
                .Builder()
                .addCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                .build()
        connectivity?.registerNetworkCallback(request, networkCallback)
    }

    private fun isUsable(capabilities: NetworkCapabilities?): Boolean = capabilities != null &&
        capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET) &&
        (allowsMobileData || capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED))

    private fun hasUsableNetwork() = networks.values.any { isMetered -> !isMetered || allowsMobileData }

    private fun updateNetwork() {
        val usable = hasUsableNetwork()
        if (usable == hasNetwork) return
        hasNetwork = usable
        showNetwork()
    }

    // The rows of the downloads going on follow.
    private fun showNetwork() {
        if (infos.isNotEmpty()) update(infos)
    }

    /** What the downloads going on have left to download: they need it on the disk too. */
    val remainingBytes: Long get() = states.entries.sumOf { (id, state) ->
        if (state is State.Downloading) state.remainingBytes.takeIf { it > 0 } ?: sizes[id] ?: 0 else 0
    }

    fun observe(owner: LifecycleOwner) {
        work.getWorkInfosByTagLiveData(TAG).observe(owner) { infos ->
            // The first answer tells which works go on, and so which partial files no work owns.
            if (!scanned) {
                scanned = true
                findKeptFiles(infos)
            }
            update(infos)
        }
    }

    /** A map of `sizeBytes`, unless it is being downloaded; again when it failed. */
    fun download(id: String, sizeBytes: Long) {
        val state = states[id]
        if (state != null && state != State.Failed) return
        sizes[id] = sizeBytes
        refused = refused - id
        interrupted = interrupted - id
        failures = failures - id
        states = states + (id to State.Downloading(0f, sizeBytes, sizeBytes = sizeBytes))
        work.enqueueUniqueWork(WORK_PREFIX + id, ExistingWorkPolicy.REPLACE, downloadRequest(id, allowsMobileData))
        onChanged?.invoke()
    }

    /** Downloads that do not fit: failed at once, with the bytes to free. */
    fun refuse(ids: Collection<String>, missingBytes: Long) {
        val failure =
            FailedDownload(
                DownloadFailure.NO_SPACE,
                missingBytes,
                CatalogNative.nativeCanRetry(DownloadFailure.NO_SPACE.code),
            )
        refused = refused + ids.associateWith { failure }
        update(infos)
    }

    /** A download stopped, its partial file removed. */
    fun cancel(id: String) {
        states = states - id
        work.cancelUniqueWork(WORK_PREFIX + id)
        forget(id)
        onChanged?.invoke()
    }

    /** A failed download no longer listed. */
    fun dismiss(id: String) {
        failedWork[id]?.let(dismissed::add)
        forget(id)
        update(infos)
    }

    // The worker deletes its own file when it ends; the kept partial file goes here.
    private fun forget(id: String) {
        refused = refused - id
        interrupted = interrupted - id
        failures = failures - id
        sizes.remove(id)
        files.execute {
            WearCore.init(context)
            PartialFiles.kept(context, id)?.delete()
        }
    }

    // After a launch, once the works going on are known.
    private fun findKeptFiles(infos: List<WorkInfo>) {
        val active = infos.filter { !it.state.isFinished }
        val activeWorks = active.map { it.id }.toSet()
        val activeIds =
            active.mapNotNull { it.downloadId }
        files.execute {
            WearCore.init(context)
            val offered = PartialFiles.clean(context, activeWorks, activeIds.toSet())
            main.post {
                val failure =
                    FailedDownload(
                        DownloadFailure.INTERRUPTED,
                        0,
                        CatalogNative.nativeCanRetry(DownloadFailure.INTERRUPTED.code),
                    )
                interrupted = offered.associateWith { failure }
                update(this.infos)
            }
        }
    }

    private fun update(infos: List<WorkInfo>) {
        this.infos = infos
        val next = HashMap<String, State>()
        val reasons = HashMap<String, FailedDownload>()
        for (info in infos) {
            val id = info.downloadId ?: continue
            when (info.state) {
                WorkInfo.State.ENQUEUED, WorkInfo.State.RUNNING, WorkInfo.State.BLOCKED -> {
                    seenActive.add(info.id)
                    reasons.remove(id)
                    next[id] = activeState(id, info)
                }

                WorkInfo.State.FAILED -> if (info.id in seenActive && info.id !in dismissed && id !in next) {
                    next[id] = State.Failed
                    failedWork[id] = info.id
                    reasons[id] = failure(info)
                }

                WorkInfo.State.SUCCEEDED ->
                    if (info.id in seenActive && handled.add(info.id)) onDownloaded?.invoke(id)

                WorkInfo.State.CANCELLED -> Unit
            }
        }
        addKept(next, reasons)
        val changed = next.keys != states.keys
        states = next
        failures = reasons
        if (changed) onChanged?.invoke()
    }

    // A download going on: checked, waiting for its network (the core's state), or how far.
    private fun activeState(id: String, info: WorkInfo): State {
        val isChecking = info.progress.getBoolean(MapDownloadWorker.KEY_CHECKING, false)
        val state = CatalogNative.nativeActiveState(isChecking, hasNetwork)
        if (state == CatalogNative.STATE_CHECKING) return State.Checking
        val waitingKey =
            if (state == CatalogNative.STATE_WAITING) CatalogNative.nativeWaitingKey(allowsMobileData) else null
        // Enqueued again for its network: where it stopped, as it is continued from there.
        if (MapDownloadWorker.KEY_PROGRESS !in info.progress.keyValueMap) {
            val size = sizes[id] ?: 0
            val shown = states[id] as? State.Downloading ?: State.Downloading(0f, size, sizeBytes = size)
            return shown.copy(waitingKey = waitingKey)
        }
        return State.Downloading(
            info.progress.getFloat(MapDownloadWorker.KEY_PROGRESS, 0f),
            info.progress.getLong(MapDownloadWorker.KEY_REMAINING_BYTES, 0),
            waitingKey,
            info.progress.getLong(MapDownloadWorker.KEY_SIZE_BYTES, 0),
        )
    }

    // A refusal or an interruption found after a launch is newer than an old failure, never than a download going on.
    private fun addKept(next: HashMap<String, State>, reasons: HashMap<String, FailedDownload>) {
        for ((id, failure) in interrupted + refused) {
            if (next[id] == null || next[id] == State.Failed) {
                next[id] = State.Failed
                reasons[id] = failure
            }
        }
    }

    private fun failure(info: WorkInfo): FailedDownload {
        val code = info.outputData.getInt(MapDownloadWorker.KEY_FAILURE, DownloadFailure.INTERRUPTED.code)
        return FailedDownload(
            DownloadFailure.of(code),
            info.outputData.getLong(MapDownloadWorker.KEY_MISSING_BYTES, 0),
            CatalogNative.nativeCanRetry(code),
        )
    }

    private companion object {
        const val WORK_PREFIX = "map-download:"
    }
}

private const val TAG = "map"
private const val ID_TAG = "map:"

private val WorkInfo.downloadId: String? get() =
    tags.firstOrNull { it.startsWith(ID_TAG) }?.removePrefix(ID_TAG)

/** The work of a download, `work` when it is there already: over any network, or without mobile data over Wi-Fi. */
internal fun downloadRequest(id: String, allowsMobileData: Boolean, work: UUID? = null): OneTimeWorkRequest =
    OneTimeWorkRequestBuilder<MapDownloadWorker>()
        .setInputData(workDataOf(MapDownloadWorker.KEY_ID to id))
        .setConstraints(
            Constraints
                .Builder()
                .setRequiredNetworkType(if (allowsMobileData) NetworkType.CONNECTED else NetworkType.UNMETERED)
                .build(),
        )
        // As short as it can be: a download stopped for its network goes on soon after it has one.
        .setBackoffCriteria(BackoffPolicy.LINEAR, WorkRequest.MIN_BACKOFF_MILLIS, TimeUnit.MILLISECONDS)
        .addTag(TAG)
        .addTag(ID_TAG + id)
        .apply { work?.let(::setId) }
        .build()

/**
 * The downloads going on wait for the new network and stay the same works, so what they have downloaded is theirs. One
 * that runs keeps its old network until it stops: over mobile data it stops itself (MapDownloadWorker).
 */
internal fun WorkManager.setNetwork(infos: List<WorkInfo>, allowsMobileData: Boolean) {
    for (info in infos.filterNot { it.state.isFinished }) {
        info.downloadId?.let { updateWork(downloadRequest(it, allowsMobileData, info.id)) }
    }
}

/** A map on the watch: its file name without the extension, and the file's size. */
internal data class LocalMap(val id: String, val sizeBytes: Long)
