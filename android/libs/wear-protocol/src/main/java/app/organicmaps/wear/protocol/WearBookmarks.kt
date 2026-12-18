package app.organicmaps.wear.protocol

/**
 * Wire contract of the phone's bookmark lists on the watch, as the watchOS app's listBookmarkCategories and
 * sendBookmarkCategory: the watch asks for the lists and for one of them; the phone puts the one asked for, or one the
 * user sends from its list, as an item that the watch imports and deletes.
 */
object WearBookmarks {
    /** A request with no data; the answer is the lists. */
    const val PATH_LISTS = "/organicmaps/bookmarks/lists"

    /** A request with a list's id; the answer says whether it is sent. */
    const val PATH_SEND = "/organicmaps/bookmarks/send"

    /** An item a list, named by its id: its name and its KML. */
    const val PATH_ITEMS = "/organicmaps/bookmarks/item"

    /** Opened on the phone by the watch: its share sheet with the text of the [KEY_TEXT] parameter. */
    const val SHARE_URI = "organicmaps-wear://share"

    // Bump only for incompatible changes, as WearNavigationData.VERSION.
    const val VERSION = 1

    const val KEY_VERSION = "version"
    const val KEY_LISTS = "lists"
    const val KEY_ID = "id"
    const val KEY_NAME = "name"
    const val KEY_BOOKMARKS = "bookmarks"
    const val KEY_TRACKS = "tracks"
    const val KEY_KML = "kml"
    const val KEY_SENT = "sent"
    const val KEY_TEXT = "text"
}

/** A list of the phone, as the user sees it there. */
data class WearBookmarkList(val id: Long, val name: String, val bookmarks: Int, val tracks: Int)
