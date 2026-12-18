package app.organicmaps.wear.protocol

/**
 * Wire contract of the phone's maps sent to the watch, as the watchOS app's listMaps and sendMaps: the watch asks for
 * the list and for some of them; the phone opens a channel per map and sends its file.
 */
object WearMaps {
    /** A request with no data; the answer is the maps. */
    const val PATH_LIST = "/organicmaps/maps/list"

    /** A request with the maps' ids; the answer says whether they are on their way. */
    const val PATH_SEND = "/organicmaps/maps/send"

    /** A channel with a map's file, named by its id. */
    const val PATH_FILE = "/organicmaps/maps/file/"

    // Bump only for incompatible changes, as WearNavigationData.VERSION.
    const val VERSION = 1

    const val KEY_VERSION = "version"
    const val KEY_MAPS = "maps"
    const val KEY_ID = "id"
    const val KEY_IDS = "ids"
    const val KEY_NAME = "name"
    const val KEY_SIZE = "size"
    const val KEY_DATA_VERSION = "data_version"
    const val KEY_SENT = "sent"
}

/** A map downloaded on the phone, as its downloader names it; its data version as the folder it is in. */
data class WearPhoneMap(val id: String, val name: String, val sizeBytes: Long, val version: Long)
