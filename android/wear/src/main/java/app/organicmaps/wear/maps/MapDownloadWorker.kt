package app.organicmaps.wear.maps

import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import android.content.pm.ServiceInfo
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.os.Build
import android.system.ErrnoException
import android.system.OsConstants
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.work.ForegroundInfo
import androidx.work.WorkInfo
import androidx.work.Worker
import androidx.work.WorkerParameters
import androidx.work.workDataOf
import app.organicmaps.wear.R
import app.organicmaps.wear.core.CatalogNative
import app.organicmaps.wear.core.WearCore
import app.organicmaps.wear.map.MapSettings
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.io.InterruptedIOException
import java.net.HttpURLConnection
import java.net.SocketException
import java.net.URL
import java.net.UnknownHostException
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/**
 * Downloads a map from the Organic Maps servers, without the phone, as MapDownloader on watchOS: from the servers the
 * meta server names, the next one when one has no such file or broke off; the file is checked against the catalog's
 * size and hash before it goes to the maps. It runs as a foreground service of the dataSync type, so that it goes on
 * with the app closed, and over Wi-Fi (or the watch's own mobile data, by the setting) rather than the phone's
 * Bluetooth link: Wear OS gives apps the slow link unless they ask for a fast network.
 *
 * The core decides what a failure is and whether the next server is tried (wearable::map_download). A disk filled
 * while downloading ends it before it is full and removes the partial file; a network lost keeps it, and the next
 * attempt continues it with a range request.
 */
internal class MapDownloadWorker(context: Context, params: WorkerParameters) : Worker(context, params) {
    private val id = inputData.getString(KEY_ID).orEmpty()

    // A terrain block's id, like "N45E012", for a terrain download.
    private val block = id.takeIf {
        it.startsWith(TerrainBlock.TERRAIN_PREFIX)
    }?.removePrefix(TerrainBlock.TERRAIN_PREFIX)
    private var lastWritten = 0L
    private val connectivity = context.getSystemService(ConnectivityManager::class.java)

    // Stopped for mobile data turned off: it goes on by itself on Wi-Fi.
    private var isHeldBack = false

    // What one attempt ended with: a failure code of the core, NONE for the file installed.
    private class Attempt(val failure: Int, val missingBytes: Long = 0)

    private class DiskFull(val missingBytes: Long) : IOException("ENOSPC")

    override fun doWork(): Result {
        WearCore.init(applicationContext)
        val name = if (block !=
            null
        ) {
            "${applicationContext.getString(R.string.watch_terrain)} $block"
        } else {
            Catalog.node(id)?.name ?: id
        }
        setForegroundAsync(foregroundInfo(name, null))
        val path = if (block != null) CatalogNative.nativeTerrainFileUrl(block) else CatalogNative.nativeFileUrl(id)
        val expected = if (block != null) CatalogNative.nativeTerrainBlockSize(block) else Catalog.node(id)?.sizeBytes
        // This worker's own file, the kept partial file taken into it (PartialFiles).
        val temp = PartialFiles.claim(applicationContext, id, getId())
        val network = FastNetwork(connectivity, MapSettings.allowsMobileData(applicationContext))
        var failure = DownloadFailure.NONE.code
        var missingBytes = 0L
        try {
            // Server after server while the failure lets the next one try (the core's rule) and the work goes on.
            val servers = servers(appVersion()).iterator()
            var triesNext = true
            while (triesNext && servers.hasNext() && !isStopped) {
                val attempt = install(URL(servers.next() + path), temp, network.network, name, expected ?: 0)
                if (attempt.failure == DownloadFailure.NONE.code) return Result.success(workDataOf(KEY_ID to id))
                failure = CatalogNative.nativeCombineFailures(failure, attempt.failure)
                missingBytes = attempt.missingBytes
                triesNext = CatalogNative.nativeTriesNextServer(attempt.failure)
            }
            // Its Wi-Fi lost, too.
            holdsBack(network.network)
        } finally {
            network.release()
        }
        return ended(temp, failure, missingBytes)
    }

    // Not installed: waiting for Wi-Fi, or failed.
    private fun ended(temp: File, lastFailure: Int, missingBytes: Long): Result {
        if (isHeldBack && !isStopped) {
            PartialFiles.release(applicationContext, id, temp, keep = true)
            return Result.retry()
        }
        val failure = if (lastFailure == DownloadFailure.NONE.code) DownloadFailure.INTERRUPTED.code else lastFailure
        // A partial file is kept only for a retry that can continue it (the core's rule); one the system stopped is
        // kept for the rerun of this work, one the user cancelled is not.
        val keep = if (isStopped) !isCancelledByUser() else CatalogNative.nativeKeepsPartial(failure)
        PartialFiles.release(applicationContext, id, temp, keep)
        Log.w(TAG, "Cannot download $id: ${DownloadFailure.of(failure)}")
        return Result.failure(workDataOf(KEY_ID to id, KEY_FAILURE to failure, KEY_MISSING_BYTES to missingBytes))
    }

    // Without mobile data a download goes on over Wi-Fi only, also one that began before it was turned off.
    private fun holdsBack(network: Network?): Boolean {
        if (!isHeldBack && !MapSettings.allowsMobileData(applicationContext)) {
            val capabilities = connectivity.getNetworkCapabilities(network ?: connectivity.activeNetwork)
            isHeldBack = capabilities?.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED) != true
        }
        return isHeldBack
    }

    // Below Android 12 the reason is not known: the file is kept, a part of the same file to continue.
    private fun isCancelledByUser(): Boolean =
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.S && stopReason == WorkInfo.STOP_REASON_CANCELLED_BY_APP

    private fun isValid(file: File): Boolean = if (block != null) {
        CatalogNative.nativeCheckTerrainFile(block, file.path)
    } else {
        CatalogNative.nativeCheckFile(id, file.path)
    }

    // A map to the maps, a terrain block to "<terrain>/<version>/<id>.twm", as on the phone.
    private fun destination(): File = if (block != null) {
        File(WearCore.terrainDir(applicationContext), CatalogNative.nativeTerrainLocalPath(block)).apply {
            parentFile?.mkdirs()
        }
    } else {
        File(WearCore.mapsDir(applicationContext), id + MAP_EXTENSION)
    }

    private fun appVersion(): String =
        applicationContext.packageManager.getPackageInfo(applicationContext.packageName, 0).versionName.orEmpty()

    // Downloaded, checked against the catalog and moved to the maps.
    private fun install(url: URL, temp: File, network: Network?, name: String, expected: Long): Attempt {
        val attempt = download(url, temp, network, name, expected)
        if (attempt.failure != DownloadFailure.NONE.code) return attempt
        setProgressAsync(workDataOf(KEY_CHECKING to true))
        // A map replaced while the app has it open stays readable to it until the app registers the new one. Not after
        // a stop: the work then ends unregistered, and the file would wait for the next launch.
        val isChecked = isValid(temp)
        if (isStopped) return Attempt(DownloadFailure.INTERRUPTED.code)
        if (isChecked && temp.renameTo(destination())) return attempt
        Log.w(TAG, "$id from $url is not the catalog's file")
        // Not continued: the next attempt starts it again.
        temp.delete()
        return Attempt(CatalogNative.nativeFailure(HttpURLConnection.HTTP_OK, false, 0))
    }

    // The whole file in `file`: a partial one of an earlier attempt is continued.
    @Suppress("CyclomaticComplexMethod", "LongMethod", "ReturnCount")
    private fun download(url: URL, file: File, network: Network?, name: String, expected: Long): Attempt {
        if (holdsBack(network)) return Attempt(DownloadFailure.INTERRUPTED.code)
        if (expected > 0 && file.length() > expected) file.delete()
        val start = file.length()
        if (expected > 0 && start == expected) return Attempt(DownloadFailure.NONE.code)
        val rest = (expected - start).coerceAtLeast(0)
        if (!CatalogNative.nativeStillFits(rest, freeBytes(file))) {
            return Attempt(DownloadFailure.NO_SPACE.code, missingBytes(rest, file))
        }
        Log.i(TAG, "Downloading $id from $url" + if (start > 0) " from byte $start" else "")
        val connection = (network?.openConnection(url) ?: url.openConnection()) as HttpURLConnection
        var status = 0
        return try {
            connection.connectTimeout = CONNECT_TIMEOUT_MS
            connection.readTimeout = READ_TIMEOUT_MS
            if (start > 0) connection.setRequestProperty("Range", "bytes=$start-")
            status = connection.responseCode
            val answer = DownloadAnswer.of(CatalogNative.nativeAnswer(status, start > 0))
            if (answer == DownloadAnswer.RESTART) {
                // The partial file is no part of the server's file: dropped, and the file asked for from its start.
                connection.disconnect()
                file.delete()
                return download(url, file, network, name, expected)
            }
            if (answer != DownloadAnswer.FROM_START && answer != DownloadAnswer.CONTINUES) {
                return Attempt(CatalogNative.nativeFailure(status, false, 0))
            }
            val continues = answer == DownloadAnswer.CONTINUES
            var written = if (continues) start else 0L
            lastWritten = written
            val length = connection.contentLengthLong
            val total = if (length > 0) written + length else expected
            // A worker stopped while it waited for the answer writes nothing.
            if (isStopped) return Attempt(DownloadFailure.INTERRUPTED.code)
            connection.inputStream.use { input ->
                FileOutputStream(file, continues).use { output ->
                    val buffer = ByteArray(BUFFER_SIZE)
                    while (!isStopped && !holdsBack(network)) {
                        val read = input.read(buffer)
                        if (read < 0) break
                        output.write(buffer, 0, read)
                        written += read
                        if (total > 0) report(written, total, name, file)
                    }
                }
            }
            when {
                isStopped || isHeldBack -> Attempt(DownloadFailure.INTERRUPTED.code)

                total <= 0 || written == total -> Attempt(DownloadFailure.NONE.code)

                // The answer ended early: the next attempt continues it.
                else -> Attempt(CatalogNative.nativeFailure(status, false, 0))
            }
        } catch (e: DiskFull) {
            Log.w(TAG, "The disk is full while downloading $id")
            Attempt(DownloadFailure.NO_SPACE.code, e.missingBytes)
        } catch (e: IOException) {
            Log.w(TAG, "Download of $id failed", e)
            val isDiskFull = e.isDiskFull()
            // Told as no space only with bytes to free (the core's rule): never "free up 0 bytes".
            val missing = if (isDiskFull) missingBytes(expected - file.length(), file) else 0
            Attempt(CatalogNative.nativeFailure(status, !isDiskFull && e.isOffline(), missing), missing)
        } finally {
            connection.disconnect()
        }
    }

    private fun freeBytes(file: File): Long = (file.parentFile ?: file).usableSpace

    private fun missingBytes(remaining: Long, file: File): Long =
        CatalogNative.nativeMissingBytes(remaining.coerceAtLeast(0), freeBytes(file))

    // Each percent to the screens with the bytes left, each fifth to the notification. Each percent the rest must
    // still fit (the core's rule, as on watchOS): other apps may fill the disk meanwhile.
    private fun report(written: Long, total: Long, name: String, file: File) {
        if (!CatalogNative.nativeIsNewPercent(lastWritten, written, total)) return
        lastWritten = written
        val progress = written.toFloat() / total
        val share = (progress * PERCENT).toInt()
        val remaining = total - written
        if (!CatalogNative.nativeStillFits(remaining, freeBytes(file))) throw DiskFull(missingBytes(remaining, file))
        setProgressAsync(
            workDataOf(KEY_PROGRESS to progress, KEY_REMAINING_BYTES to remaining, KEY_SIZE_BYTES to total),
        )
        if (share % NOTIFICATION_STEP == 0) setForegroundAsync(foregroundInfo(name, share))
    }

    private fun foregroundInfo(name: String, percent: Int?): ForegroundInfo {
        val manager = applicationContext.getSystemService(NotificationManager::class.java)
        val title = applicationContext.getString(R.string.downloader_downloading)
        manager.createNotificationChannel(NotificationChannel(CHANNEL, title, NotificationManager.IMPORTANCE_LOW))
        val notification =
            NotificationCompat
                .Builder(applicationContext, CHANNEL)
                .setSmallIcon(android.R.drawable.stat_sys_download)
                .setContentTitle(name)
                .setProgress(PERCENT, percent ?: 0, percent == null)
                .setOngoing(true)
                .setSilent(true)
                .build()
        return ForegroundInfo(id.hashCode(), notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC)
    }

    /** A fast network for the download, released after it; null when none comes in time (the default one then). */
    private class FastNetwork(private val connectivity: ConnectivityManager, allowsMobileData: Boolean) {
        private val available = CountDownLatch(1)

        @Volatile
        var network: Network? = null
            private set

        private val callback =
            object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(network: Network) {
                    this@FastNetwork.network = network
                    available.countDown()
                }

                override fun onUnavailable() = available.countDown()
            }

        init {
            val request =
                NetworkRequest
                    .Builder()
                    .addCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                    .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            if (allowsMobileData) request.addTransportType(NetworkCapabilities.TRANSPORT_CELLULAR)
            connectivity.requestNetwork(request.build(), callback, NETWORK_TIMEOUT_MS)
            available.await(NETWORK_TIMEOUT_MS.toLong(), TimeUnit.MILLISECONDS)
        }

        fun release() = connectivity.unregisterNetworkCallback(callback)
    }

    companion object {
        const val KEY_ID = "id"
        const val KEY_PROGRESS = "progress"
        const val KEY_CHECKING = "checking"
        const val KEY_REMAINING_BYTES = "remainingBytes"
        const val KEY_SIZE_BYTES = "sizeBytes"
        const val KEY_FAILURE = "failure"
        const val KEY_MISSING_BYTES = "missingBytes"
        const val MAP_EXTENSION = ".mwm"

        private const val TAG = "MapDownload"
        private const val CHANNEL = "downloads"
        private const val BUFFER_SIZE = 64 * 1024
        private const val PERCENT = 100
        private const val NOTIFICATION_STEP = 5
        private const val CONNECT_TIMEOUT_MS = 15_000
        private const val READ_TIMEOUT_MS = 30_000
        private const val META_TIMEOUT_MS = 10_000
        private const val NETWORK_TIMEOUT_MS = 10_000

        private var servers: List<String>? = null

        // From the meta server, as the phone gets them, or the built-in ones; once per process.
        @Synchronized
        private fun servers(appVersion: String): List<String> {
            servers?.let { return it }
            val answer =
                try {
                    val connection = URL(CatalogNative.nativeMetaServerUrl()).openConnection() as HttpURLConnection
                    connection.connectTimeout = META_TIMEOUT_MS
                    connection.readTimeout = META_TIMEOUT_MS
                    connection.setRequestProperty("X-OM-DataVersion", CatalogNative.nativeDataVersion().toString())
                    connection.setRequestProperty("X-OM-AppVersion", appVersion)
                    try {
                        connection.inputStream.bufferedReader().use { it.readText() }
                    } finally {
                        connection.disconnect()
                    }
                } catch (e: IOException) {
                    Log.w(TAG, "No answer from the meta server", e)
                    ""
                }
            return CatalogNative.nativeServers(answer).toList().also { servers = it }
        }
    }
}

// A write that failed on a full disk.
private fun Throwable.isDiskFull(): Boolean = generateSequence(this) { it.cause }.any {
    (it as? ErrnoException)?.errno == OsConstants.ENOSPC || it.message?.contains("ENOSPC") == true
}

// A network that cannot be reached, or one that broke off mid-file; a timeout too.
private fun IOException.isOffline(): Boolean =
    this is SocketException || this is UnknownHostException || this is InterruptedIOException
