package app.organicmaps.wear.ui

import android.content.Context
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.WearCore
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.maps.LocalMap
import app.organicmaps.wear.maps.MapDownloadWorker
import app.organicmaps.wear.maps.MapDownloads
import java.io.File
import java.util.concurrent.Executors

/**
 * The maps on the watch and their downloads, as WatchLibrary and AppModel's downloads on watchOS: a downloaded map is
 * registered at once, the world maps come with the first country map, a deleted one is forgotten before its file
 * goes. `onChanged` tells whether country maps are left.
 */
internal class MapsState(
    context: Context,
    private val renderer: MapRenderer,
    val downloads: MapDownloads,
    private val allowsMobileData: () -> Boolean,
    private val onChanged: (Boolean) -> Unit,
) {
    private val app = context.applicationContext
    private val dir = WearCore.mapsDir(app)
    private val catalog = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())

    /** All maps on the watch, the world maps included. */
    var maps by mutableStateOf(read())
        private set

    /** As the phone's downloader lists them: without the world maps. */
    val countryMaps: List<LocalMap> get() = maps.filterNot { it.id in Catalog.WORLD_MAPS }

    init {
        downloads.onDownloaded = { id -> renderer.registerMap(file(id).path, ::changed) }
    }

    fun isOnWatch(id: String) = maps.any { it.id == id }

    /** A map of the catalog, with the world maps when they are missing. */
    fun download(id: String) {
        if (id !in Catalog.WORLD_MAPS) {
            Catalog.WORLD_MAPS
                .filter { !isOnWatch(it) && downloads.states[it] == null }
                .forEach { downloads.download(it, allowsMobileData()) }
        }
        downloads.download(id, allowsMobileData())
    }

    fun delete(map: LocalMap) {
        renderer.deregisterMap(file(map.id).path) { hasMaps ->
            file(map.id).delete()
            changed(hasMaps)
        }
    }

    /** Catalog work off the main thread, the answer on it. */
    fun <T> withCatalog(work: () -> T, onResult: (T) -> Unit) {
        catalog.execute {
            WearCore.init(app)
            val result = work()
            main.post { onResult(result) }
        }
    }

    private fun changed(hasMaps: Boolean) {
        maps = read()
        onChanged(hasMaps)
    }

    private fun file(id: String) = File(dir, id + MapDownloadWorker.MAP_EXTENSION)

    private fun read(): List<LocalMap> = dir
        .listFiles { file -> file.name.endsWith(MapDownloadWorker.MAP_EXTENSION) }
        .orEmpty()
        .map { LocalMap(it.name.removeSuffix(MapDownloadWorker.MAP_EXTENSION), it.length()) }
        .sortedBy { it.id }
}
