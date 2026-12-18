package app.organicmaps.wear.ui

/** Where the lists lead. */
internal class BookmarkLinks(
    val collection: (Long) -> Unit,
    val bookmark: (Long, Int) -> Unit,
    val track: (Long, Int) -> Unit,
    val phone: () -> Unit,
    val map: () -> Unit,
)
