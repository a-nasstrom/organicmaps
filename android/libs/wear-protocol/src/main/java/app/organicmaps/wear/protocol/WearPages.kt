package app.organicmaps.wear.protocol

/**
 * Pages the watch opens on the phone (WearBookmarks.SHARE_URI, WearHealthData.ASK_URI): the watch adds a token as the
 * [KEY_OPENED] parameter, and the phone's page sends it back as it opens. The system's own answer to the watch may say
 * it failed while the page did open (wearos P2-5); an older phone sends nothing, and the system's answer stands.
 */
object WearPages {
    /** A message from the phone: the token of a page that opened there. */
    const val PATH_OPENED = "/organicmaps/pages/opened"

    /** The page's parameter that names its token. */
    const val KEY_OPENED = "opened"

    fun opened(token: String): ByteArray = token.toByteArray(Charsets.UTF_8)

    fun isOpened(data: ByteArray, token: String): Boolean = data.contentEquals(opened(token))
}
