package app.organicmaps.wear.protocol.gms

import app.organicmaps.wear.protocol.WearBookmarkList
import app.organicmaps.wear.protocol.WearBookmarks
import com.google.android.gms.wearable.DataMap

/** The requests and answers of [WearBookmarks] as message bytes; null for those of another version. */
object WearBookmarksCodec {
    fun encodeLists(lists: List<WearBookmarkList>): ByteArray = message {
        putDataMapArrayList(
            WearBookmarks.KEY_LISTS,
            lists.mapTo(ArrayList()) { list ->
                DataMap().apply {
                    putLong(WearBookmarks.KEY_ID, list.id)
                    putString(WearBookmarks.KEY_NAME, list.name)
                    putInt(WearBookmarks.KEY_BOOKMARKS, list.bookmarks)
                    putInt(WearBookmarks.KEY_TRACKS, list.tracks)
                }
            },
        )
    }

    fun decodeLists(bytes: ByteArray): List<WearBookmarkList>? = read(bytes)?.let { map ->
        map.getDataMapArrayList(WearBookmarks.KEY_LISTS)?.map {
            WearBookmarkList(
                it.getLong(WearBookmarks.KEY_ID),
                it.getString(WearBookmarks.KEY_NAME, ""),
                it.getInt(WearBookmarks.KEY_BOOKMARKS),
                it.getInt(WearBookmarks.KEY_TRACKS),
            )
        }
    }

    fun encodeSend(id: Long): ByteArray = message { putLong(WearBookmarks.KEY_ID, id) }

    fun decodeSend(bytes: ByteArray): Long? =
        read(bytes)?.takeIf { it.containsKey(WearBookmarks.KEY_ID) }?.getLong(WearBookmarks.KEY_ID)

    fun encodeSent(isSent: Boolean): ByteArray = message { putBoolean(WearBookmarks.KEY_SENT, isSent) }

    fun decodeSent(bytes: ByteArray): Boolean = read(bytes)?.getBoolean(WearBookmarks.KEY_SENT) ?: false

    private fun message(fill: DataMap.() -> Unit): ByteArray = DataMap()
        .apply {
            putInt(WearBookmarks.KEY_VERSION, WearBookmarks.VERSION)
            fill()
        }.toByteArray()

    private fun read(bytes: ByteArray): DataMap? = try {
        DataMap.fromByteArray(bytes).takeIf { it.getInt(WearBookmarks.KEY_VERSION) == WearBookmarks.VERSION }
    } catch (_: IllegalArgumentException) {
        null
    }
}
