package app.organicmaps.sdk.wear

import app.organicmaps.wear.protocol.WearBookmarkList

/**
 * The phone's bookmark lists for the watch. Called on the main thread, answers there; null when they cannot be read.
 */
interface WearBookmarksSource {
    fun lists(onLists: (List<WearBookmarkList>?) -> Unit)

    /** The list as a KML file, written for sharing: a zip of the one file. */
    fun export(id: Long, onFile: (String?) -> Unit)
}

/** Sends a list to the watch, told on the main thread whether it is on its way. */
fun interface WearBookmarksSender {
    fun send(id: Long, onDone: (Boolean) -> Unit)
}

/** A map file of the phone to send. */
class WearMapFile(val map: app.organicmaps.wear.protocol.WearPhoneMap, val path: String)

/**
 * The phone's downloaded maps for the watch. Called on the main thread, answers there; null when they cannot be read.
 */
fun interface WearMapsSource {
    fun maps(onMaps: (List<WearMapFile>?) -> Unit)
}
