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

    fun country(mapId: String): CatalogNode? = readNodes(CatalogNative.nativeCountry(mapId)).firstOrNull()

    /** The maps of a group, or the map itself. */
    fun maps(id: String): List<CatalogNode> = readNodes(CatalogNative.nativeMaps(id))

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
