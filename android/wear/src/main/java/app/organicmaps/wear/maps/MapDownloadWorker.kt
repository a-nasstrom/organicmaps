package app.organicmaps.wear.maps

import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import android.content.pm.ServiceInfo
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.work.ForegroundInfo
import androidx.work.Worker
import androidx.work.WorkerParameters
import androidx.work.workDataOf
import app.organicmaps.wear.R
import app.organicmaps.wear.core.CatalogNative
import app.organicmaps.wear.core.WearCore
import java.io.File
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/**
 * Downloads a map from the Organic Maps servers, without the phone, as MapDownloader on watchOS: from the servers the
 * meta server names, the next one when one fails; the file is checked against the catalog's size and hash before it
 * goes to the maps. It runs as a foreground service of the dataSync type, so that it goes on with the app closed, and
 * over Wi-Fi (or the watch's own mobile data, by the setting) rather than the phone's Bluetooth link: Wear OS gives
 * apps the slow link unless they ask for a fast network.
 */
internal class MapDownloadWorker(context: Context, params: WorkerParameters) : Worker(context, params) {
    private val id = inputData.getString(KEY_ID).orEmpty()

    // A terrain block's id, like "N45E012", for a terrain download.
    private val block = id.takeIf {
        it.startsWith(TerrainBlock.TERRAIN_PREFIX)
    }?.removePrefix(TerrainBlock.TERRAIN_PREFIX)
    private var lastShare = -1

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
        val downloads = File(applicationContext.cacheDir, DOWNLOADS_DIR).apply { mkdirs() }
        val temp = File(downloads, id.replace('/', '_') + ".tmp")
        val network = FastNetwork(applicationContext, inputData.getBoolean(KEY_MOBILE_DATA, true))
        try {
            for (server in servers(appVersion())) {
                if (isStopped) break
                if (install(URL(server + path), temp, network.network, name)) {
                    return Result.success(workDataOf(KEY_ID to id))
                }
            }
        } finally {
            network.release()
            temp.delete()
        }
        Log.w(TAG, "Cannot download $id")
        return Result.failure(workDataOf(KEY_ID to id))
    }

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
    private fun install(url: URL, temp: File, network: Network?, name: String): Boolean {
        if (!download(url, temp, network, name)) return false
        setProgressAsync(workDataOf(KEY_CHECKING to true))
        // A map replaced while the app has it open stays readable to it until the app registers the new one.
        if (isValid(temp) && temp.renameTo(destination())) return true
        Log.w(TAG, "$id from $url is not the catalog's file")
        return false
    }

    // True when the whole file came.
    private fun download(url: URL, file: File, network: Network?, name: String): Boolean {
        Log.i(TAG, "Downloading $id from $url")
        val connection = (network?.openConnection(url) ?: url.openConnection()) as HttpURLConnection
        return try {
            connection.connectTimeout = CONNECT_TIMEOUT_MS
            connection.readTimeout = READ_TIMEOUT_MS
            if (connection.responseCode != HttpURLConnection.HTTP_OK) return false
            val total = connection.contentLengthLong
            var written = 0L
            connection.inputStream.use { input ->
                file.outputStream().use { output ->
                    val buffer = ByteArray(BUFFER_SIZE)
                    while (!isStopped) {
                        val read = input.read(buffer)
                        if (read < 0) break
                        output.write(buffer, 0, read)
                        written += read
                        if (total > 0) report(written.toFloat() / total, name)
                    }
                }
            }
            !isStopped && (total <= 0 || written == total)
        } catch (e: IOException) {
            Log.w(TAG, "Download of $id failed", e)
            false
        } finally {
            connection.disconnect()
        }
    }

    // Each percent to the screens, each fifth to the notification.
    private fun report(progress: Float, name: String) {
        val share = (progress * PERCENT).toInt()
        if (share == lastShare) return
        lastShare = share
        setProgressAsync(workDataOf(KEY_PROGRESS to progress))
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
    private class FastNetwork(context: Context, allowsMobileData: Boolean) {
        private val connectivity = context.getSystemService(ConnectivityManager::class.java)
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
        const val KEY_MOBILE_DATA = "mobileData"
        const val KEY_PROGRESS = "progress"
        const val KEY_CHECKING = "checking"
        const val MAP_EXTENSION = ".mwm"

        private const val TAG = "MapDownload"
        private const val CHANNEL = "downloads"
        private const val DOWNLOADS_DIR = "MapDownloads"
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
