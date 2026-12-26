package app.organicmaps.wear.ui

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.CatalogNative
import app.organicmaps.wear.core.WearCore
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.maps.LocalMap
import app.organicmaps.wear.maps.MapDownloadWorker
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.maps.PartialFiles
import app.organicmaps.wear.maps.PhoneMaps
import app.organicmaps.wear.maps.TerrainBlock
import java.io.File
import java.util.concurrent.Executors

/**
 * The maps on the watch and their downloads, as WatchLibrary and AppModel's downloads on watchOS: a downloaded map is
 * registered at once, the world maps come with the first country map and the terrain with every map, a deleted map
 * is forgotten before its file goes, with the terrain no other map needs. A map older than the catalog's is outdated,
 * as on the phone. A map whose file the core could not read is damaged: not on the map, downloaded again on a tap,
 * its file kept until the new one replaces it; a damaged file the catalog does not know can only be deleted.
 * Downloads start only when all their files fit on the disk with the core's reserve. `onChanged` tells whether country
 * maps are left.
 */
@Suppress("TooManyFunctions")
internal class MapsState(
    context: Context,
    private val renderer: MapRenderer,
    val downloads: MapDownloads,
    private val allowsMobileData: () -> Boolean,
    private val onChanged: (Boolean) -> Unit,
) {
    /** What the phone's "Update All" downloads: maps older than the catalog's, missing world maps and terrain. */
    data class Updates(
        val maps: List<String> = emptyList(),
        val terrain: List<String> = emptyList(),
        val sizeBytes: Long = 0,
    ) {
        val isEmpty: Boolean get() = maps.isEmpty() && terrain.isEmpty()
    }

    private val app = context.applicationContext
    private val dir = WearCore.mapsDir(app)
    private val terrainDir = WearCore.terrainDir(app)
    private val catalog = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())

    /** All maps on the watch, the world maps included. */
    var maps by mutableStateOf(read())
        private set

    /** As the phone's downloader lists them: without the world maps. */
    val countryMaps: List<LocalMap> get() = maps.filterNot { it.id in Catalog.WORLD_MAPS }

    /** What there is to update, looked up again when maps, terrain or downloads change. */
    var updates by mutableStateOf(Updates())
        private set

    /** The phone's maps, sent to the watch when asked for. */
    val phone: PhoneMaps = PhoneMaps(app) { id, file -> install(id, file) { phone.installed(id) } }

    /** The download a tap would cancel, until the answer (CancelDownloadDialog). */
    var cancelling by mutableStateOf<Cancelling?>(null)

    private var versions by mutableStateOf<Map<String, Long>>(emptyMap())

    /** Maps whose files the core could not read. */
    private var broken by mutableStateOf<Set<String>>(emptySet())

    /**
     * Of those, the ones looked up in the catalog, and the catalog's maps among them: the others cannot be had again.
     */
    private var checkedBroken by mutableStateOf<Set<String>>(emptySet())
    private var knownBroken by mutableStateOf<Set<String>>(emptySet())

    /** What the last "Update All" started: its row stays while they download, so that the rows below do not move. */
    private var updating by mutableStateOf<Set<String>>(emptySet())
    private var catalogVersion by mutableLongStateOf(0L)

    init {
        phone.start()
        downloads.onDownloaded = { id ->
            if (id.startsWith(TerrainBlock.TERRAIN_PREFIX)) {
                renderer.registerTerrain(terrainDir.path + File.separator, ::changed)
            } else {
                renderer.registerMap(file(id).path, ::changed)
            }
        }
        downloads.onChanged = ::refreshUpdates
        withCatalog(Catalog::dataVersion) {
            catalogVersion = it
            refreshUpdates()
        }
    }

    /** A usable map: a damaged one is downloaded as a missing one. */
    fun isOnWatch(id: String) = maps.any { it.id == id } && id !in broken

    fun isDamaged(id: String) = id in broken

    /** Whether the catalog has a damaged map, a wearable::map_download::Known code: not yet known until looked up. */
    fun known(id: String): Int = when (id) {
        !in checkedBroken -> KNOWN_NOT_YET
        in knownBroken -> KNOWN_YES
        else -> KNOWN_NO
    }

    /** Whether the downloads of the last "Update All" go on. */
    val isUpdating: Boolean get() = updating.any { downloads.states[it].isActive() }

    /** The maps' versions from the core, once it has registered them. */
    fun refresh() = renderer.mapsInfo(::changed)

    /** A map on the watch older than the downloadable one. */
    fun isOutdated(id: String): Boolean {
        val version = versions[id] ?: return false
        return catalogVersion > 0 && version < catalogVersion
    }

    /** A map of the catalog, with the world maps when they are missing; as the phone, its terrain comes with it. */
    fun download(id: String) = download(listOf(id))

    /**
     * Maps or terrain blocks with the world maps and the terrain that come with them, when all of them fit with the
     * downloads going on. Otherwise none starts: `onRefused` gets the bytes to free; without it the files are failed
     * with the reason, to show on their rows.
     */
    fun download(ids: List<String>, onRefused: ((Long) -> Unit)? = null) {
        val wanted = ids.filter(::isIdle).distinct()
        if (wanted.isEmpty()) return
        val present = present()
        val pending = downloads.remainingBytes
        withCatalog({
            // The core's download set, as on watchOS: the world maps and the missing terrain come with a map, and a
            // kept partial file counts once.
            val set = Catalog.downloadSet(wanted, present, PartialFiles.keptBytes(app), terrainDir.path)
            set to CatalogNative.nativeMissingBytes(set.restBytes + pending, dir.usableSpace)
        }) { (set, missingBytes) ->
            if (missingBytes > 0) {
                Log.w(TAG, "${set.sizes.keys} do not fit: $missingBytes bytes more are needed")
                if (onRefused != null) onRefused(missingBytes) else downloads.refuse(wanted, missingBytes)
                return@withCatalog
            }
            set.sizes.filterKeys(::isIdle).forEach { (id, size) -> downloads.download(id, allowsMobileData(), size) }
        }
    }

    /**
     * The size each row of the catalog shows, by node id, as on watchOS: what a download of it would fetch and store,
     * the world maps and the terrain with it (the core's download set, as the free-space check counts it).
     */
    fun shownSizes(ids: List<String>, onResult: (Map<String, Long>) -> Unit) {
        if (ids.isEmpty()) return
        val present = present()
        withCatalog({ Catalog.shownSizes(ids.distinct(), present, terrainDir.path) }, onResult)
    }

    // What needs nothing: the maps usable on the watch and the downloads going on.
    private fun present(): Set<String> =
        maps.map { it.id }.filter(::isOnWatch).toSet() + downloads.states.filterValues { it.isActive() }.keys

    /**
     * What a tap on a row of a map or a terrain block, shown by its [name], does about its download; asking to
     * delete is the row's.
     */
    fun tap(id: String, name: String, tap: RowTap) {
        when (tap) {
            RowTap.DOWNLOAD -> download(id)
            RowTap.CANCEL -> cancelling = Cancelling(id, name)
            RowTap.DISMISS -> downloads.dismiss(id)
            RowTap.NONE, RowTap.ASK_DELETE -> Unit
        }
    }

    fun update(updates: Updates, onRefused: (Long) -> Unit) {
        updating = (updates.maps + updates.terrain).toSet()
        download(updates.maps + updates.terrain, onRefused)
    }

    /**
     * A map's file the phone sent, as AppModel's installMap on watchOS: in place of the one on the watch, registered at
     * once; the world maps and its terrain come from the servers, as with a map downloaded here.
     */
    fun install(id: String, received: File, onDone: () -> Unit) {
        val target = file(id)
        renderer.deregisterMap(target.path) {
            if (!received.renameTo(target)) {
                Log.w(TAG, "Cannot keep the map $id")
                received.delete()
                onDone()
                return@deregisterMap
            }
            renderer.registerMap(target.path) { info ->
                changed(info)
                onDone()
            }
        }
        if (id !in Catalog.WORLD_MAPS) {
            withCatalog({ missingTerrain(listOf(id)) }) { blocks ->
                download(Catalog.WORLD_MAPS.filterNot(::isOnWatch) + blocks)
            }
        }
    }

    fun delete(map: LocalMap) {
        val others = maps.map { it.id }.filter { it != map.id }
        renderer.deregisterMap(file(map.id).path) { info ->
            file(map.id).delete()
            changed(info)
        }
        // Its terrain, unless another map needs the same blocks.
        withCatalog({
            val kept = others.flatMap(Catalog::terrainBlocks).map { it.id }.toSet()
            Catalog.terrainBlocks(map.id).map { it.id }.filterNot { it in kept }
        }) { blocks ->
            if (blocks.isEmpty()) return@withCatalog
            renderer.deregisterTerrain(blocks) { info ->
                withCatalog({ blocks.forEach { terrainFile(it).delete() } }) { changed(info) }
            }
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

    private fun isIdle(id: String): Boolean = !downloads.states[id].isActive()

    private fun changed(info: MapRenderer.MapsInfo) {
        maps = read()
        versions = info.versions
        broken = info.broken
        withCatalog({ info.broken.filter(CatalogNative::nativeIsMap).toSet() }) {
            knownBroken = it
            checkedBroken = info.broken
        }
        onChanged(info.hasMaps)
        refreshUpdates()
    }

    private fun refreshUpdates() {
        // A damaged world map comes again with "Update All": it is not in the list to tap.
        val outdated =
            maps.map { it.id }.filter {
                (isOutdated(it) || (it in Catalog.WORLD_MAPS && isDamaged(it))) && downloads.states[it] == null
            }
        // Whether "Update All" is offered is the core's (OffersUpdateAll): not without a country map.
        val worldMaps = Catalog.WORLD_MAPS.filter { !isOnWatch(it) && downloads.states[it] == null }
        val ids = maps.map { it.id }
        val downloading = downloads.states.keys
        withCatalog({
            val mapIds = outdated + worldMaps
            val terrain = missingTerrainBlocks(ids).filter { it.downloadId !in downloading }
            Updates(
                maps = mapIds,
                terrain = terrain.map { it.downloadId },
                sizeBytes = mapIds.sumOf { Catalog.node(it)?.sizeBytes ?: 0 } + terrain.sumOf { it.sizeBytes },
            )
        }) { updates = it }
    }

    // The download ids of the blocks of the maps that are not on the watch.
    private fun missingTerrain(mapIds: List<String>): List<String> = missingTerrainBlocks(mapIds).map { it.downloadId }

    private fun missingTerrainBlocks(mapIds: List<String>): List<TerrainBlock> =
        mapIds.flatMap(Catalog::terrainBlocks).distinctBy { it.id }.filterNot { terrainFile(it.id).exists() }

    private fun terrainFile(blockId: String) = File(terrainDir, CatalogNative.nativeTerrainLocalPath(blockId))

    private fun file(id: String) = File(dir, id + MapDownloadWorker.MAP_EXTENSION)

    private fun read(): List<LocalMap> = dir
        .listFiles { file -> file.name.endsWith(MapDownloadWorker.MAP_EXTENSION) }
        .orEmpty()
        .map { LocalMap(it.name.removeSuffix(MapDownloadWorker.MAP_EXTENSION), it.length()) }
        .sortedBy { it.id }

    private companion object {
        const val TAG = "MapsState"
        const val KNOWN_NOT_YET = 0
        const val KNOWN_YES = 1
        const val KNOWN_NO = 2
    }
}

/** Being downloaded or checked, not failed. */
internal fun MapDownloads.State?.isActive(): Boolean =
    this is MapDownloads.State.Downloading || this == MapDownloads.State.Checking
