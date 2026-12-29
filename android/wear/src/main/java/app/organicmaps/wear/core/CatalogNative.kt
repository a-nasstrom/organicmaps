package app.organicmaps.wear.core

/** The core's maps catalog (WearCatalogJni.cpp), safe to call from any thread once [WearCore.init] ran. */
@Suppress("TooManyFunctions")
internal object CatalogNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** Nodes of WearCatalogJni.cpp: the children of a group, the root for an empty id. */
    @JvmStatic
    external fun nativeChildren(parentId: String): ByteArray

    @JvmStatic
    external fun nativeSearch(query: String, maxCount: Int): ByteArray

    @JvmStatic
    external fun nativeMapAt(lat: Double, lon: Double): ByteArray

    @JvmStatic
    external fun nativeNode(id: String): ByteArray

    /** The country of the map: its group under the root, or the map itself when it is a whole country. */
    @JvmStatic
    external fun nativeCountry(mapId: String): ByteArray

    /** The maps of a group, or the map itself. */
    @JvmStatic
    external fun nativeMaps(id: String): ByteArray

    @JvmStatic
    external fun nativeDataVersion(): Long

    /** The map's file relative to a server, like "maps/261110/Andorra.mwm". */
    @JvmStatic
    external fun nativeFileUrl(id: String): String

    /** Whether the file is the map of this data version: its size and hash. */
    @JvmStatic
    external fun nativeCheckFile(id: String, path: String): Boolean

    /** The terrain blocks of the map, downloaded with it: per block its id like "N45E012" and its size. */
    @JvmStatic
    external fun nativeTerrainBlocks(mapId: String): ByteArray

    /** The block's file relative to a server; empty for an unknown block. */
    @JvmStatic
    external fun nativeTerrainFileUrl(blockId: String): String

    /** Where the block is kept in the terrain directory, "<version>/<id>.twm", as on the phone. */
    @JvmStatic
    external fun nativeTerrainLocalPath(blockId: String): String

    @JvmStatic
    external fun nativeCheckTerrainFile(blockId: String, path: String): Boolean

    /** Download servers from the meta server's answer, the built-in ones when it cannot be read. */
    @JvmStatic
    external fun nativeServers(metaAnswer: String): Array<String>

    @JvmStatic
    external fun nativeMetaServerUrl(): String

    /** The name of a download's partial file, with the version and size of its file; empty for an unknown id. */
    @JvmStatic
    external fun nativePartialName(downloadId: String): String

    /** The download id of a partial file of this catalog's files; empty for another name or a stale one. */
    @JvmStatic
    external fun nativePartialDownloadId(name: String): String

    /** A map's localized name; for a file the catalog does not know, its words. */
    @JvmStatic
    external fun nativeName(id: String): String

    /** Whether the id is a map of the catalog. */
    @JvmStatic
    external fun nativeIsMap(id: String): Boolean

    /** The size of a terrain block like "N45E012", 0 for an unknown one. */
    @JvmStatic
    external fun nativeTerrainBlockSize(blockId: String): Long

    /** The bytes to free so that downloads of `bytes` fit with the core's reserve; 0 when they fit. */
    @JvmStatic
    external fun nativeMissingBytes(bytes: Long, freeBytes: Long): Long

    /** Whether `written` crossed a percent of `total` since `writtenBefore`: the space is checked then. */
    @JvmStatic
    external fun nativeIsNewPercent(writtenBefore: Long, written: Long, total: Long): Boolean

    /**
     * The size each row of the catalog shows, in the order of [nodeIds] (wearable::MapsCatalog::GetShownSize): what a
     * download of its maps not on the watch fetches and stores, with the world maps and the terrain.
     */
    @JvmStatic
    external fun nativeShownSizes(nodeIds: Array<String>, present: Array<String>, terrainDir: String): LongArray

    /** What a download of maps or terrain blocks brings: the layout of WearCatalogJni.cpp, read by Catalog.kt. */
    @JvmStatic
    external fun nativeDownloadSet(
        downloadIds: Array<String>,
        present: Array<String>,
        keptIds: Array<String>,
        keptBytes: LongArray,
        terrainDir: String,
    ): ByteArray

    /** At the start of each attempt and once per percent: whether the download's own rest still fits. */
    @JvmStatic
    external fun nativeStillFits(remainingBytes: Long, freeBytes: Long): Boolean

    /**
     * The failure of one attempt, a [app.organicmaps.wear.maps.DownloadFailure] code; `httpStatus` 0 without one;
     * `missingBytes` for a write failed as on a full disk: no space only when it is above 0.
     */
    @JvmStatic
    external fun nativeFailure(httpStatus: Int, isOffline: Boolean, missingBytes: Long): Int

    /** What the answer brings, a [app.organicmaps.wear.maps.DownloadAnswer] code; `isRange` for a resumed download. */
    @JvmStatic
    external fun nativeAnswer(httpStatus: Int, isRange: Boolean): Int

    @JvmStatic
    external fun nativeTriesNextServer(failure: Int): Boolean

    @JvmStatic
    external fun nativeCombineFailures(previous: Int, attempt: Int): Int

    @JvmStatic
    external fun nativeCanRetry(failure: Int): Boolean

    /** Whether a failed download keeps its partial file to be continued. */
    @JvmStatic
    external fun nativeKeepsPartial(failure: Int): Boolean

    /** The row of a map on the watch, a [app.organicmaps.wear.ui.MapRow] code; `known` and `download` codes too. */
    @JvmStatic
    external fun nativeLocalMapRow(isDamaged: Boolean, known: Int, isOutdated: Boolean, download: Int): Int

    /** What a tap on the row of a map on the watch does, a [app.organicmaps.wear.ui.RowTap] code. */
    @JvmStatic
    external fun nativeLocalMapTap(
        isDamaged: Boolean,
        known: Int,
        isOutdated: Boolean,
        download: Int,
        failure: Int,
    ): Int

    /** A tap on a map of the catalog or on a download's own row, a [app.organicmaps.wear.ui.RowTap] code. */
    @JvmStatic
    external fun nativeDownloadTap(download: Int, failure: Int, isStored: Boolean): Int

    /** A download going on (wearable::map_download::GetActiveState): checking, waiting for its network, downloading. */
    @JvmStatic
    external fun nativeActiveState(isChecking: Boolean, hasNetwork: Boolean): Int

    /** The string key of what a waiting download waits for: any network, or Wi-Fi. */
    @JvmStatic
    external fun nativeWaitingKey(allowsMobileData: Boolean): String

    /** wearable::map_download::DownloadState's codes. */
    const val STATE_CHECKING = 2
    const val STATE_WAITING = 4

    @JvmStatic
    external fun nativeOffersUpdateAll(hasCountryMaps: Boolean, hasUpdates: Boolean, isUpdating: Boolean): Boolean

    /** The string key of the failure's text. */
    @JvmStatic
    external fun nativeFailureKey(failure: Int): String
}
