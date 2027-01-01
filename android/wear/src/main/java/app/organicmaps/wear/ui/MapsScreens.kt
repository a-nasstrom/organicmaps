package app.organicmaps.wear.ui

import android.app.RemoteInput
import android.content.Context
import android.text.format.Formatter
import android.view.inputmethod.EditorInfo
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.CircularProgressIndicatorDefaults
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.ProgressIndicatorDefaults
import androidx.wear.compose.material3.Text
import androidx.wear.input.RemoteInputIntentHelper
import androidx.wear.input.wearableExtender
import app.organicmaps.wear.R
import app.organicmaps.wear.core.CatalogNative
import app.organicmaps.wear.core.WearStrings
import app.organicmaps.wear.library.nameOrder
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.maps.CatalogNode
import app.organicmaps.wear.maps.DownloadFailure
import app.organicmaps.wear.maps.FailedDownload
import app.organicmaps.wear.maps.LocalMap
import app.organicmaps.wear.maps.MapDownloads
import app.organicmaps.wear.maps.PhoneMapFailure
import app.organicmaps.wear.maps.TerrainBlock
import app.organicmaps.wear.protocol.WearPhoneMap

/**
 * The maps on the watch, as MapsScreen in the watchOS app: "Update All" when maps are older than the catalog's or
 * terrain is missing (kept while its downloads go on, so that the rows under the finger stay), those being downloaded
 * (a tap cancels, or retries a failed one), those on the watch with their size (a tap updates an outdated one or
 * downloads a damaged one again, shows its download in the row and cancels it, a long tap offers to delete, as does a
 * tap on the others), and the way to download more.
 */
@Composable
internal fun MapsScreen(state: AppState, onDownload: () -> Unit, onPhone: () -> Unit) {
    val maps = state.maps
    val names = rememberNames(state, maps.downloads.states.keys + maps.countryMaps.map { it.id })
    val listed =
        remember(maps.countryMaps, names) {
            maps.countryMaps.sortedWith(compareBy(nameOrder()) { names[it.id] ?: it.id })
        }
    var deleting by remember { mutableStateOf<LocalMap?>(null) }
    var refused by remember { mutableStateOf<Long?>(null) }
    val labels = MapsLabels()
    ListScreen(stringResource(R.string.watch_maps)) {
        val offersUpdateAll =
            CatalogNative.nativeOffersUpdateAll(maps.countryMaps.isNotEmpty(), !maps.updates.isEmpty, maps.isUpdating)
        if (offersUpdateAll) updateAll(maps, labels, refused) { refused = it }
        // The maps listed below download in their own rows.
        downloading(maps, names, labels.downloading) { id -> maps.countryMaps.none { it.id == id } }
        section(labels.onWatch)
        if (maps.countryMaps.isEmpty()) plain { PlainText(labels.noMaps) }
        // As the phone's downloader, without the world maps.
        listed.forEach { map -> localMap(maps, map, names, labels.outdated) { deleting = map } }
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = onDownload,
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_download), contentDescription = null) },
                label = { Marquee(labels.download) },
            )
        }
        // As the watchOS app's Maps: those downloaded on the phone, sent over.
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = onPhone,
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_phone), contentDescription = null) },
                label = { Marquee(stringResource(R.string.watch_from_phone)) },
            )
        }
    }
    DeleteMapDialog(deleting, names, onDelete = maps::delete, onDismiss = { deleting = null })
}

private class MapsLabels(text: (Int) -> String) {
    val updateAll = text(R.string.downloader_update_all_button)
    val downloading = text(R.string.downloader_downloading)

    // A batch row while its downloads go on: "Downloading…", not the section's "Downloading:".
    val busy = text(R.string.downloading)
    val onWatch = text(R.string.watch_on_watch)
    val noMaps = text(R.string.downloader_no_downloaded_maps_title)
    val download = text(R.string.download)
    val outdated = text(R.string.downloader_status_outdated)
}

@Composable
private fun MapsLabels(): MapsLabels {
    // As stringResource reads them, anew with the configuration.
    LocalConfiguration.current
    return MapsLabels(LocalContext.current::getString)
}

// As the phone's downloader: the outdated maps and the missing terrain at once, with their size; the bytes to free
// when they do not fit; while they download, the row stays without a tap.
private fun ListRows.updateAll(maps: MapsState, labels: MapsLabels, refused: Long?, onRefused: (Long?) -> Unit) {
    row { modifier, transformation ->
        val context = LocalContext.current
        val updates = maps.updates
        FilledTonalButton(
            onClick = {
                onRefused(null)
                maps.update(updates, onRefused)
            },
            enabled = !updates.isEmpty,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_update), contentDescription = null, tint = palette.good) },
            label = { Marquee(labels.updateAll) },
            secondaryLabel = {
                Marquee(
                    when {
                        refused != null -> noSpaceText(context, refused)
                        updates.isEmpty -> labels.busy
                        else -> Formatter.formatShortFileSize(context, updates.sizeBytes)
                    },
                )
            },
        )
    }
}

/**
 * The maps and terrain being downloaded: a tap asks to cancel one, retries a failed one or drops one that cannot be
 * had.
 */
internal fun ListRows.downloading(
    maps: MapsState,
    names: Map<String, String>,
    title: String?,
    filter: (String) -> Boolean = { true },
) {
    val downloads = maps.downloads.states.filterKeys(filter)
    if (downloads.isEmpty()) return
    title?.let(::section)
    downloads.keys.sorted().forEach { id ->
        val download = downloads.getValue(id)
        row { modifier, transformation ->
            val context = LocalContext.current
            val failure = maps.downloads.failures[id]
            FilledTonalButton(
                onClick = { maps.tap(id, names[id] ?: id, downloadTap(download, failure)) },
                modifier = modifier,
                transformation = transformation,
                label = { Marquee(names[id] ?: id) },
                secondaryLabel = { Marquee(statusText(context, download, failure)) },
                icon = { StatusIcon(download, isStored = false, failure = failure, cancels = true) },
            )
        }
    }
}

/** What a tap on a row does: the codes of wearable::map_download::Tap. DOWNLOAD also retries a failed download. */
internal enum class RowTap {
    NONE,
    DOWNLOAD,
    CANCEL,
    DISMISS,
    ASK_DELETE,
    ;

    companion object {
        fun of(code: Int): RowTap = entries[code]
    }
}

/** What the row of a map on the watch shows: the codes of wearable::map_download::MapRow. */
internal enum class MapRow {
    STORED,
    OUTDATED,
    DAMAGED,
    DAMAGED_UNKNOWN,
    DOWNLOADING,
    CHECKING,
    FAILED,
    WAITING,
    ;

    companion object {
        fun of(code: Int): MapRow = entries[code]
    }
}

/** The code of wearable::map_download::DownloadState. */
internal fun MapDownloads.State?.code(): Int = when (this) {
    null -> 0
    is MapDownloads.State.Downloading -> if (isWaiting) CatalogNative.STATE_WAITING else 1
    MapDownloads.State.Checking -> 2
    MapDownloads.State.Failed -> 3
}

/** The core's tap on a map of the catalog or on a download's own row: download, cancel, retry or drop. */
internal fun downloadTap(download: MapDownloads.State?, failure: FailedDownload?, isStored: Boolean = false): RowTap =
    RowTap.of(
        CatalogNative.nativeDownloadTap(download.code(), failure?.failure?.code ?: DownloadFailure.NONE.code, isStored),
    )

private fun ListRows.localMap(
    maps: MapsState,
    map: LocalMap,
    names: Map<String, String>,
    outdated: String,
    onDelete: () -> Unit,
) {
    row(RowBin.ofSaved(onDelete)) { modifier, transformation ->
        val context = LocalContext.current
        val download = maps.downloads.states[map.id]
        val failure = maps.downloads.failures[map.id]
        val name = names[map.id] ?: map.id
        // The core's row and tap, as on watchOS.
        val isDamaged = maps.isDamaged(map.id)
        val known = maps.known(map.id)
        val isOutdated = maps.isOutdated(map.id)
        val failureCode = failure?.failure?.code ?: DownloadFailure.NONE.code
        val status = MapRow.of(CatalogNative.nativeLocalMapRow(isDamaged, known, isOutdated, download.code()))
        val tap =
            RowTap.of(CatalogNative.nativeLocalMapTap(isDamaged, known, isOutdated, download.code(), failureCode))
        val size = Formatter.formatShortFileSize(context, map.sizeBytes)
        val downloadText = download?.let { statusText(context, it, failure) }.orEmpty()
        val secondary = localMapText(status, tap, size, outdated, downloadText)
        FilledTonalButton(
            onClick = { if (tap == RowTap.ASK_DELETE) onDelete() else maps.tap(map.id, name, tap) },
            onLongClick = onDelete,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(name) },
            secondaryLabel = { Marquee(secondary) },
            icon = localMapIcon(status, download, failure),
        )
    }
}

// The second line of a map's row by the core's state of it.
@Composable
private fun localMapText(status: MapRow, tap: RowTap, size: String, outdated: String, downloadText: String): String {
    val damaged = stringResource(R.string.watch_map_damaged)
    return when (status) {
        MapRow.DAMAGED ->
            if (tap == RowTap.DOWNLOAD) damaged + " • " + stringResource(R.string.watch_download_again) else damaged

        MapRow.DAMAGED_UNKNOWN -> damaged + " • " + stringResource(R.string.delete)

        MapRow.OUTDATED -> "$size • $outdated"

        MapRow.STORED -> size

        MapRow.DOWNLOADING, MapRow.WAITING, MapRow.CHECKING, MapRow.FAILED -> downloadText
    }
}

// The icon of a map's row by the core's state of it.
private fun localMapIcon(
    status: MapRow,
    download: MapDownloads.State?,
    failure: FailedDownload?,
): @Composable BoxScope.() -> Unit = when (status) {
    MapRow.DAMAGED, MapRow.DAMAGED_UNKNOWN -> {
        { Icon(painterResource(R.drawable.ic_error), contentDescription = null, tint = palette.danger) }
    }

    MapRow.OUTDATED -> {
        { Icon(painterResource(R.drawable.ic_update), contentDescription = null) }
    }

    MapRow.DOWNLOADING, MapRow.WAITING, MapRow.CHECKING, MapRow.FAILED -> {
        { StatusIcon(download, isStored = false, failure = failure, cancels = true) }
    }

    MapRow.STORED -> {
        { StatusIcon(download = null, isStored = true) }
    }
}

/**
 * Maps on the servers, as DownloadScreen in the watchOS app: of the root, the map here and a search, then the
 * countries; of a country, all its missing maps at once, then its regions.
 */
@Composable
internal fun DownloadScreen(state: AppState, parentId: String?, onOpen: (String) -> Unit) {
    val catalog = rememberCatalog(state, parentId)
    val search = rememberSearch(state)
    val maps = state.maps
    // As the phone's downloader of a country: all its maps at once. The row stays while they download, so that the
    // rows under the finger do not move.
    val notOnWatch = catalog.groupMaps.filter { !maps.isOnWatch(it.id) }
    val missing = notOnWatch.filter { !maps.downloads.states[it.id].isActive() }
    var refused by remember(parentId) { mutableStateOf<Long?>(null) }
    val sizes = rememberShownSizes(
        maps,
        listOfNotNull(parentId, catalog.nearby?.id) + catalog.children.orEmpty().map { it.id } +
            search.found.map { it.id },
    )
    val labels = DownloadLabels()
    ListScreen(catalog.group?.name ?: stringResource(R.string.download)) {
        if (parentId != null && notOnWatch.size > 1) {
            downloadAll(maps, GroupMissing(missing, sizes[parentId]), labels, refused) { refused = it }
        }
        if (parentId == null) {
            catalog.nearby?.let { node ->
                section(if (catalog.isNearMe) labels.near else labels.onMap)
                catalogRow(state, node, sizes[node.id], onOpen)
            }
            searchRows(state, search, labels, sizes, onOpen)
        }
        if (search.query.isEmpty()) {
            val nodes = catalog.children
            if (nodes == null) {
                plain { Waiting(Modifier.size(PROGRESS)) }
            } else {
                nodes.forEach { catalogRow(state, it, sizes[it.id], onOpen) }
            }
        }
    }
}

// The size each row shows, by node id (the core's: what a download of it fetches and stores), anew as maps come and
// downloads start: a first country map brings the world maps, which the next ones then do not.
@Composable
private fun rememberShownSizes(maps: MapsState, ids: List<String>): Map<String, Long> {
    var sizes by remember { mutableStateOf<Map<String, Long>>(emptyMap()) }
    val active = maps.downloads.states.filterValues { it.isActive() }.keys
    LaunchedEffect(ids, maps.maps, active) { maps.shownSizes(ids) { sizes = it } }
    return sizes
}

/** The size one row or card shows for a map or a group (the core's); [fallback] until it is known. */
@Composable
internal fun rememberShownSize(maps: MapsState, id: String, fallback: Long): Long =
    rememberShownSizes(maps, listOf(id))[id] ?: fallback

// What a download screen lists: a group's children, its name and maps; the map here at the root.
private class CatalogContent {
    var children by mutableStateOf<List<CatalogNode>?>(null)
    var group by mutableStateOf<CatalogNode?>(null)
    var groupMaps by mutableStateOf<List<CatalogNode>>(emptyList())
    var nearby by mutableStateOf<CatalogNode?>(null)

    // Whether the map first is the position's, or the place shown on the map's when the position is not known.
    var isNearMe by mutableStateOf(true)
}

@Composable
private fun rememberCatalog(state: AppState, parentId: String?): CatalogContent {
    val content = remember(parentId) { CatalogContent() }
    val maps = state.maps
    LaunchedEffect(parentId) {
        // A whole country in one map: the map itself.
        maps.withCatalog({ Catalog.children(parentId).ifEmpty { parentId?.let(Catalog::maps).orEmpty() } }) {
            content.children = it
        }
        if (parentId != null) {
            maps.withCatalog({ Catalog.node(parentId) to Catalog.maps(parentId) }) { (node, nodeMaps) ->
                content.group = node
                content.groupMaps = nodeMaps
            }
        } else {
            // First the map here, as on watchOS: the position's, else the place shown on the map's.
            val position = state.model.myPosition()
            content.isNearMe = position != null
            val (lat, lon) = position ?: (state.model.lat to state.model.lon)
            maps.withCatalog({ Catalog.mapAt(lat, lon) }) { content.nearby = it }
        }
    }
    return content
}

// The query typed or dictated in the system's input, and the maps found.
private class CatalogSearch {
    var launch: () -> Unit = {}
    var query by mutableStateOf("")
    var found by mutableStateOf<List<CatalogNode>>(emptyList())
}

@Composable
private fun rememberSearch(state: AppState): CatalogSearch {
    val hint = stringResource(R.string.downloader_search_field_hint)
    val search = remember { CatalogSearch() }
    val launcher =
        rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
            val text = result.data?.let { RemoteInput.getResultsFromIntent(it)?.getCharSequence(QUERY_KEY) }
            if (text != null) search.query = text.toString().trim()
        }
    search.launch = { launcher.launch(searchIntent(hint)) }
    LaunchedEffect(search.query) {
        val query = search.query
        if (query.isEmpty()) {
            search.found = emptyList()
        } else {
            state.maps.withCatalog({ Catalog.search(query) }) { search.found = it }
        }
    }
    return search
}

private class DownloadLabels(
    val downloadAll: String,
    // While its downloads go on: "Downloading…".
    val busy: String,
    val near: String,
    val onMap: String,
    val searchHint: String,
    val notFound: String,
)

@Composable
private fun DownloadLabels() = DownloadLabels(
    downloadAll = stringResource(R.string.downloader_download_all_button),
    busy = stringResource(R.string.downloading),
    near = stringResource(R.string.downloader_near_me_subtitle),
    onMap = stringResource(R.string.watch_download_on_map),
    searchHint = stringResource(R.string.downloader_search_field_hint),
    notFound = stringResource(R.string.search_not_found),
)

// All the group's maps that are not on the watch, if all of them fit; the bytes to free when they do not.
// A group's maps not on the watch nor coming, and what their download brings (the core's) once it is known.
private class GroupMissing(val maps: List<CatalogNode>, val shownSize: Long?)

private fun ListRows.downloadAll(
    maps: MapsState,
    group: GroupMissing,
    labels: DownloadLabels,
    refused: Long?,
    onRefused: (Long?) -> Unit,
) {
    val missing = group.maps
    row { modifier, transformation ->
        val context = LocalContext.current
        FilledTonalButton(
            onClick = {
                onRefused(null)
                maps.download(missing.map { it.id }, onRefused)
            },
            enabled = missing.isNotEmpty(),
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_download), contentDescription = null) },
            label = { Marquee(labels.downloadAll) },
            secondaryLabel = {
                Marquee(
                    when {
                        refused != null -> noSpaceText(context, refused)

                        missing.isEmpty() -> labels.busy

                        else -> Formatter.formatShortFileSize(
                            context,
                            group.shownSize ?: missing.sumOf {
                                it.sizeBytes
                            },
                        )
                    },
                )
            },
        )
    }
}

private fun ListRows.searchRows(
    state: AppState,
    search: CatalogSearch,
    labels: DownloadLabels,
    sizes: Map<String, Long>,
    onOpen: (String) -> Unit,
) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = search.launch,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_search), contentDescription = null) },
            label = { Marquee(search.query.ifEmpty { labels.searchHint }) },
        )
    }
    if (search.query.isNotEmpty() && search.found.isEmpty()) plain { PlainText(labels.notFound) }
    search.found.forEach { catalogRow(state, it, sizes[it.id], onOpen) }
}

// A group opens its maps; a map shows whether it is on the watch or coming, and a tap downloads it, asks to cancel its
// download or retries a failed one, where it was started.
private fun ListRows.catalogRow(state: AppState, node: CatalogNode, shownSize: Long?, onOpen: (String) -> Unit) {
    row { modifier, transformation ->
        val context = LocalContext.current
        val maps = state.maps
        val download = maps.downloads.states[node.id]
        val failure = maps.downloads.failures[node.id]
        // An outdated map is offered again, as on watchOS: its update.
        val isOutdated = maps.isOutdated(node.id)
        val isStored = maps.isOnWatch(node.id) && !isOutdated
        // What it brings, the world maps and the terrain too (the core's); the catalog's until that is known.
        val size = Formatter.formatShortFileSize(context, shownSize ?: node.sizeBytes)
        FilledTonalButton(
            onClick = {
                if (node.isMap) {
                    maps.tap(node.id, node.name, downloadTap(download, failure, isStored))
                } else {
                    onOpen(node.id)
                }
            },
            enabled = !node.isMap || !isStored || download != null,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(node.name) },
            secondaryLabel = {
                Marquee(if (node.isMap && download != null) statusText(context, download, failure) else size)
            },
            icon = {
                if (node.isMap) {
                    StatusIcon(download, isStored, isOutdated, failure, cancels = true)
                } else {
                    Icon(painterResource(R.drawable.ic_chevron_right), contentDescription = null)
                }
            },
        )
    }
}

// As the watchOS rows' icons: the progress (with a cross where a tap cancels), the check of a stored map, a failure,
// or the download arrow.
@Composable
internal fun StatusIcon(
    download: MapDownloads.State?,
    isStored: Boolean,
    isOutdated: Boolean = false,
    failure: FailedDownload? = null,
    cancels: Boolean = false,
) {
    when (download) {
        is MapDownloads.State.Downloading -> Box(contentAlignment = Alignment.Center) {
            DownloadRing(download.progress)
            if (cancels) CancelMark()
        }

        // Moments from being installed: not cancelled (the core's tap), so without the cross.
        MapDownloads.State.Checking -> Waiting(Modifier.size(ICON))

        MapDownloads.State.Failed ->
            Icon(
                painterResource(if (failure?.canRetry == false) R.drawable.ic_close else R.drawable.ic_error),
                contentDescription = null,
                tint = palette.danger,
            )

        null ->
            if (isStored) {
                Icon(painterResource(R.drawable.ic_check), contentDescription = null, tint = palette.good)
            } else if (isOutdated) {
                Icon(painterResource(R.drawable.ic_update), contentDescription = null)
            } else {
                Icon(painterResource(R.drawable.ic_download), contentDescription = null)
            }
    }
}

// By itself its line is one for a ring as large as the screen, a blot in an icon's size, and its track is of the row's
// own color.
@Composable
private fun DownloadRing(progress: Float) {
    ProgressRing(
        progress,
        Modifier.size(ICON),
        colors = ProgressIndicatorDefaults.colors(
            trackColor = MaterialTheme.colorScheme.primary.copy(alpha = RING_TRACK_ALPHA),
        ),
        strokeWidth = CircularProgressIndicatorDefaults.IndeterminateStrokeWidth,
    )
}

@Composable
private fun CancelMark() {
    Icon(
        painterResource(R.drawable.ic_close),
        contentDescription = stringResource(R.string.cancel),
        modifier = Modifier.size(CANCEL_MARK),
    )
}

/**
 * The progress and the size, or why it failed and, where a tap on the text does it, that it retries; the core's text
 * for each cause.
 */
internal fun statusText(
    context: Context,
    download: MapDownloads.State,
    failure: FailedDownload?,
    tellsRetry: Boolean = true,
): String = when (download) {
    is MapDownloads.State.Downloading -> {
        val percent = percentText(download.progress)
        // Going on without a network it may use: told so, as on watchOS.
        val more =
            download.waitingKey?.let(WearStrings::localizedString)
                ?: download.sizeBytes.takeIf { it > 0 }?.let { Formatter.formatShortFileSize(context, it) }
        listOfNotNull(percent, more).joinToString(SEPARATOR)
    }

    MapDownloads.State.Checking -> "100 %"

    MapDownloads.State.Failed -> if (failure == null) {
        context.getString(R.string.downloader_status_failed)
    } else {
        val reason = reasonText(context, failure.failure, failure.missingBytes)
        if (failure.canRetry && tellsRetry) "$reason • ${context.getString(R.string.downloader_retry)}" else reason
    }
}

/** A share done, as "38 %". */
internal fun percentText(progress: Float): String = "${(progress * PERCENT).toInt()} %"

private fun reasonText(context: Context, failure: DownloadFailure, missingBytes: Long): String {
    val text = WearStrings.localizedString(CatalogNative.nativeFailureKey(failure.code))
    return if (failure == DownloadFailure.NO_SPACE) {
        text.format(Formatter.formatShortFileSize(context, missingBytes))
    } else {
        text
    }
}

private fun noSpaceText(context: Context, missingBytes: Long) =
    reasonText(context, DownloadFailure.NO_SPACE, missingBytes)

/** The download asked about, by the name its row shows. */
internal data class Cancelling(val id: String, val name: String) {
    /** Not once it is over by itself: there is nothing left to cancel. */
    fun isGoingOn(states: Map<String, MapDownloads.State>) = states[id] is MapDownloads.State.Downloading
}

/**
 * What is downloaded is dropped with the download, by a tap on any part of its row: asked once, over any screen.
 * Answered in words, as a cross would be read as the cancel itself.
 */
@Composable
internal fun CancelDownloadDialog(maps: MapsState) {
    val asked = maps.cancelling
    val isAsking = asked?.isGoingOn(maps.downloads.states) == true
    LaunchedEffect(isAsking) { if (!isAsking) maps.cancelling = null }
    val close = { maps.cancelling = null }
    AnswerDialog(
        asked.takeIf { isAsking },
        question = { QuestionText(it.name) },
        onDismiss = close,
        answer = { MainAnswer(R.string.continue_button, close) },
    ) { map ->
        answerRow(R.string.cancel_download) {
            maps.downloads.cancel(map.id)
            close()
        }
    }
}

@Composable
private fun DeleteMapDialog(
    map: LocalMap?,
    names: Map<String, String>,
    onDelete: (LocalMap) -> Unit,
    onDismiss: () -> Unit,
) {
    val name = map?.let { names[it.id] ?: it.id }.orEmpty()
    ConfirmDialog(map != null, stringResource(R.string.downloader_delete_map), onDismiss, name) {
        map?.let(onDelete)
        onDismiss()
    }
}

// A map's localized name; a terrain block's "Terrain N45E012", as WatchLibrary.name(of:).
private fun name(id: String, terrain: String): String = if (id.startsWith(TerrainBlock.TERRAIN_PREFIX)) {
    "$terrain ${id.removePrefix(TerrainBlock.TERRAIN_PREFIX)}"
} else {
    Catalog.name(id)
}

// A note in a list, as the watchOS lists' secondary text.
@Composable
internal fun PlainText(text: String) {
    Text(
        text,
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        textAlign = TextAlign.Center,
        modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 4.dp),
    )
}

// The maps' localized names from the catalog, looked up once each.
@Composable
internal fun rememberNames(state: AppState, ids: Collection<String>): Map<String, String> {
    val terrain = stringResource(R.string.watch_terrain)
    var names by remember { mutableStateOf<Map<String, String>>(emptyMap()) }
    val missing = ids.filterNot { it in names }
    LaunchedEffect(missing) {
        if (missing.isNotEmpty()) {
            state.maps.withCatalog({ missing.associateWith { name(it, terrain) } }) { names = names + it }
        }
    }
    return names
}

// The system's input, typed or dictated, as the watch's text fields are.
private fun searchIntent(hint: String) = RemoteInputIntentHelper.createActionRemoteInputIntent().also {
    RemoteInputIntentHelper.putRemoteInputsExtra(
        it,
        listOf(
            RemoteInput
                .Builder(QUERY_KEY)
                .setLabel(hint)
                .wearableExtender {
                    setEmojisAllowed(false)
                    setInputActionType(EditorInfo.IME_ACTION_SEARCH)
                }.build(),
        ),
    )
}

private const val QUERY_KEY = "query"
private const val PERCENT = 100
private val ICON = 24.dp

// As large as the ring around it lets it be: the target is the whole row (at least 48 dp), which a tap cancels.
private val CANCEL_MARK = 16.dp
private const val RING_TRACK_ALPHA = 0.3f
private val PROGRESS = 32.dp

/**
 * The maps downloaded on the phone, as the watchOS app's PhoneMapsScreen: a tap sends one over, marked on its way, then
 * on the watch when it has the phone's size.
 */
@Composable
internal fun PhoneMapsScreen(state: AppState) {
    val maps = state.maps
    var found by remember { mutableStateOf<List<WearPhoneMap>?>(null) }
    var isAway by remember { mutableStateOf(false) }
    val load = {
        isAway = false
        found = null
        maps.phone.list { list -> if (list == null) isAway = true else found = list }
    }
    LaunchedEffect(Unit) { load() }
    val context = LocalContext.current
    val retry: (@Composable () -> Unit)? = if (isAway) ({ MainAnswer(R.string.downloader_retry, load) }) else null
    ListScreen(stringResource(R.string.watch_from_phone), answer = retry) {
        val list = found
        when {
            list != null -> list.forEach { map -> phoneMap(maps, map, context) }
            isAway -> awayRow()
            else -> plain { Progress() }
        }
    }
}

// A map on the phone: its size, or why it did not come, as a download tells it; a tap asks for it (again).
private fun ListRows.phoneMap(maps: MapsState, map: WearPhoneMap, context: Context) {
    val isPending = map.id in maps.phone.pending
    val isStored = maps.maps.any { it.id == map.id && it.sizeBytes == map.sizeBytes } && !maps.isDamaged(map.id)
    val failure = maps.phone.failures[map.id]
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = { maps.phone.ask(listOf(map)) },
            enabled = !isPending,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(map.name) },
            secondaryLabel = {
                val text =
                    when (failure?.cause) {
                        null -> Formatter.formatShortFileSize(context, map.sizeBytes)

                        PhoneMapFailure.Cause.PHONE_AWAY -> stringResource(R.string.watch_phone_not_connected)

                        PhoneMapFailure.Cause.NO_SPACE ->
                            reasonText(context, DownloadFailure.NO_SPACE, failure.missingBytes)

                        PhoneMapFailure.Cause.INTERRUPTED -> reasonText(context, DownloadFailure.INTERRUPTED, 0)
                    }
                Marquee(text)
            },
            icon = {
                when {
                    isPending -> Waiting(Modifier.size(STATUS_ICON))
                    failure != null -> Icon(painterResource(R.drawable.ic_error), null, tint = palette.danger)
                    isStored -> Icon(painterResource(R.drawable.ic_check), null, tint = palette.good)
                    else -> Icon(painterResource(R.drawable.ic_download), contentDescription = null)
                }
            },
        )
    }
}

private val STATUS_ICON = 24.dp
