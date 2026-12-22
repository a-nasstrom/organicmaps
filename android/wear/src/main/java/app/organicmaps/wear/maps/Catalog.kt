package app.organicmaps.wear.maps

import app.organicmaps.wear.core.CatalogNative
import app.organicmaps.wear.map.string
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** A map or a group of the countries tree (wearable::MapsCatalog::Node): its localized name and size. */
internal data class CatalogNode(
    val id: String,
    val name: String,
    val isMap: Boolean,
    val sizeBytes: Long,
    val mapsCount: Int,
)

/** A terrain file (.twm) of contour lines and hill shading, downloaded with the maps it covers. */
internal data class TerrainBlock(val id: String, val sizeBytes: Long) {
    /** Its download id, as MapDownloader.terrainId on watchOS: "terrain/N45E012". */
    val downloadId: String get() = TERRAIN_PREFIX + id

    companion object {
        const val TERRAIN_PREFIX = "terrain/"
    }
}

/**
 * What a download brings (wearable::MapsCatalog::DownloadSet): the files with their sizes, and the rest to download.
 */
internal data class DownloadSet(val sizes: Map<String, Long>, val restBytes: Long)

/**
 * The maps the watch can download by itself, as MapDownloader's catalog on watchOS. Calls read files: off the main
 * thread.
 */
internal object Catalog {
    /** The world maps: downloaded with the first country map, not listed among the countries. */
    val WORLD_MAPS = listOf("WorldCoasts", "World")

    private const val SEARCH_RESULTS = 30

    fun children(parentId: String?): List<CatalogNode> = readNodes(CatalogNative.nativeChildren(parentId.orEmpty()))

    fun search(query: String): List<CatalogNode> = readNodes(CatalogNative.nativeSearch(query, SEARCH_RESULTS))

    fun mapAt(lat: Double, lon: Double): CatalogNode? = readNodes(CatalogNative.nativeMapAt(lat, lon)).firstOrNull()

    fun node(id: String): CatalogNode? = readNodes(CatalogNative.nativeNode(id)).firstOrNull()

    /** A map's localized name; for a file the catalog does not know, its words. */
    fun name(id: String): String = CatalogNative.nativeName(id)

    fun country(mapId: String): CatalogNode? = readNodes(CatalogNative.nativeCountry(mapId)).firstOrNull()

    /** The maps of a group, or the map itself. */
    fun maps(id: String): List<CatalogNode> = readNodes(CatalogNative.nativeMaps(id))

    fun dataVersion(): Long = CatalogNative.nativeDataVersion()

    fun terrainBlocks(mapId: String): List<TerrainBlock> {
        val buffer = ByteBuffer.wrap(CatalogNative.nativeTerrainBlocks(mapId)).order(ByteOrder.LITTLE_ENDIAN)
        return List(buffer.int) { TerrainBlock(buffer.string(), buffer.double.toLong()) }
    }

    /** The size each row of the catalog shows, by node id: what a download of it fetches and stores. */
    fun shownSizes(ids: List<String>, present: Set<String>, terrainDir: String): Map<String, Long> {
        val sizes = CatalogNative.nativeShownSizes(ids.toTypedArray(), present.toTypedArray(), terrainDir)
        return ids.zip(sizes.toList()).toMap()
    }

    /**
     * What a download of maps or terrain blocks (none being downloaded) brings: those, the world maps with a country
     * map, the terrain of the maps not in `terrainDir`. `present`: download ids usable on the watch or being
     * downloaded; `kept`: bytes of kept partial files.
     */
    fun downloadSet(ids: List<String>, present: Set<String>, kept: Map<String, Long>, terrainDir: String): DownloadSet {
        val keptIds = kept.keys.toTypedArray()
        val bytes =
            CatalogNative.nativeDownloadSet(
                ids.toTypedArray(),
                present.toTypedArray(),
                keptIds,
                LongArray(keptIds.size) { kept.getValue(keptIds[it]) },
                terrainDir,
            )
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val sizes = LinkedHashMap<String, Long>()
        repeat(buffer.int) {
            val id = buffer.string()
            sizes[id] = buffer.double.toLong()
            buffer.double
        }
        return DownloadSet(sizes, buffer.double.toLong())
    }

    /** The layout of WearCatalogJni.cpp. */
    fun readNodes(bytes: ByteArray): List<CatalogNode> {
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        return List(buffer.int) {
            CatalogNode(
                id = buffer.string(),
                name = buffer.string(),
                isMap = buffer.get().toInt() != 0,
                sizeBytes = buffer.double.toLong(),
                mapsCount = buffer.int,
            )
        }
    }
}
