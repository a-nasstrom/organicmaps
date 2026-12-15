package app.organicmaps.wear.ui

import android.app.RemoteInput
import android.content.Context
import android.text.format.Formatter
import android.view.inputmethod.EditorInfo
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import androidx.wear.input.RemoteInputIntentHelper
import androidx.wear.input.wearableExtender
import app.organicmaps.wear.R
import app.organicmaps.wear.maps.Catalog
import app.organicmaps.wear.maps.CatalogNode
import app.organicmaps.wear.maps.LocalMap
import app.organicmaps.wear.maps.MapDownloads

/**
 * The maps on the watch, as MapsScreen in the watchOS app: those being downloaded (a tap cancels, or retries a failed
 * one), those on the watch with their size (a tap offers to delete), and the way to download more. Updates come with
 * W2.2, the phone's maps with W5.
 */
@Composable
internal fun MapsScreen(state: AppState, onDownload: () -> Unit) {
    val context = LocalContext.current
    val maps = state.maps
    val names = rememberNames(state, maps.downloads.states.keys + maps.countryMaps.map { it.id })
    var deleting by remember { mutableStateOf<LocalMap?>(null) }
    val downloadingTitle = stringResource(R.string.downloader_downloading)
    val onWatchTitle = stringResource(R.string.watch_on_watch)
    val noMaps = stringResource(R.string.downloader_no_downloaded_maps_title)
    val downloadLabel = stringResource(R.string.download)
    ListScreen(stringResource(R.string.watch_maps)) {
        val downloads = maps.downloads.states
        if (downloads.isNotEmpty()) {
            section(downloadingTitle)
            downloads.keys.sorted().forEach { id ->
                val download = downloads.getValue(id)
                row { modifier, transformation ->
                    FilledTonalButton(
                        onClick = {
                            if (download == MapDownloads.State.Failed) maps.download(id) else maps.downloads.cancel(id)
                        },
                        modifier = modifier,
                        transformation = transformation,
                        label = { Text(names[id] ?: id, maxLines = 2) },
                        secondaryLabel = { Text(statusText(context, download)) },
                        icon = { StatusIcon(download, isStored = false) },
                    )
                }
            }
        }
        section(onWatchTitle)
        if (maps.countryMaps.isEmpty()) {
            plain { PlainText(noMaps) }
        }
        // As the phone's downloader, without the world maps.
        maps.countryMaps.forEach { map ->
            row { modifier, transformation ->
                FilledTonalButton(
                    onClick = { deleting = map },
                    modifier = modifier,
                    transformation = transformation,
                    label = { Text(names[map.id] ?: map.id, maxLines = 2) },
                    secondaryLabel = { Text(Formatter.formatShortFileSize(context, map.sizeBytes)) },
                )
            }
        }
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = onDownload,
                modifier = modifier,
                transformation = transformation,
                icon = { Icon(painterResource(R.drawable.ic_download), contentDescription = null) },
                label = { Text(downloadLabel) },
            )
        }
    }
    DeleteMapDialog(deleting, names, onDelete = maps::delete, onDismiss = { deleting = null })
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
    // As the phone's downloader of a country: all its maps at once.
    val missing = catalog.groupMaps.filter { !maps.isOnWatch(it.id) && maps.downloads.states[it.id] == null }
    val labels = DownloadLabels()
    ListScreen(catalog.group?.name ?: stringResource(R.string.download)) {
        if (parentId != null && missing.size > 1) downloadAll(state, missing, labels.downloadAll)
        if (parentId == null) {
            catalog.nearby?.let { node ->
                section(labels.near)
                catalogRow(state, node, onOpen)
            }
            searchRows(state, search, labels, onOpen)
        }
        if (search.query.isEmpty()) {
            val nodes = catalog.children
            if (nodes == null) {
                plain { CircularProgressIndicator(modifier = Modifier.size(PROGRESS)) }
            } else {
                nodes.forEach { catalogRow(state, it, onOpen) }
            }
        }
    }
}

// What a download screen lists: a group's children, its name and maps; the map here at the root.
private class CatalogContent {
    var children by mutableStateOf<List<CatalogNode>?>(null)
    var group by mutableStateOf<CatalogNode?>(null)
    var groupMaps by mutableStateOf<List<CatalogNode>>(emptyList())
    var nearby by mutableStateOf<CatalogNode?>(null)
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
            state.model.myPosition()?.let { (lat, lon) ->
                maps.withCatalog({ Catalog.mapAt(lat, lon) }) { content.nearby = it }
            }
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

private class DownloadLabels(val downloadAll: String, val near: String, val searchHint: String, val notFound: String)

@Composable
private fun DownloadLabels() = DownloadLabels(
    downloadAll = stringResource(R.string.downloader_download_all_button),
    near = stringResource(R.string.downloader_near_me_subtitle),
    searchHint = stringResource(R.string.downloader_search_field_hint),
    notFound = stringResource(R.string.search_not_found),
)

private fun ListRows.downloadAll(state: AppState, missing: List<CatalogNode>, label: String) {
    row { modifier, transformation ->
        val context = LocalContext.current
        FilledTonalButton(
            onClick = { missing.forEach { state.maps.download(it.id) } },
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_download), contentDescription = null) },
            label = { Text(label) },
            secondaryLabel = { Text(Formatter.formatShortFileSize(context, missing.sumOf { it.sizeBytes })) },
        )
    }
}

private fun ListRows.searchRows(
    state: AppState,
    search: CatalogSearch,
    labels: DownloadLabels,
    onOpen: (String) -> Unit,
) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = search.launch,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_search), contentDescription = null) },
            label = { Text(search.query.ifEmpty { labels.searchHint }, maxLines = 1) },
        )
    }
    if (search.query.isNotEmpty() && search.found.isEmpty()) plain { PlainText(labels.notFound) }
    search.found.forEach { catalogRow(state, it, onOpen) }
}

// A group opens its maps; a map shows whether it is on the watch or coming, and a tap downloads it.
private fun ListRows.catalogRow(state: AppState, node: CatalogNode, onOpen: (String) -> Unit) {
    row { modifier, transformation ->
        val context = LocalContext.current
        val maps = state.maps
        val download = maps.downloads.states[node.id]
        val isStored = maps.isOnWatch(node.id)
        FilledTonalButton(
            onClick = { if (node.isMap) maps.download(node.id) else onOpen(node.id) },
            enabled = !node.isMap || (!isStored && (download == null || download == MapDownloads.State.Failed)),
            modifier = modifier,
            transformation = transformation,
            label = { Text(node.name, maxLines = 2) },
            secondaryLabel = { Text(Formatter.formatShortFileSize(context, node.sizeBytes)) },
            icon = if (node.isMap) ({ StatusIcon(download, isStored) }) else null,
        )
    }
}

// As the watchOS rows' icons: the progress, the check of a stored map, a failure, or the download arrow.
@Composable
private fun StatusIcon(download: MapDownloads.State?, isStored: Boolean) {
    when (download) {
        is MapDownloads.State.Downloading ->
            CircularProgressIndicator(progress = { download.progress }, modifier = Modifier.size(ICON))

        MapDownloads.State.Checking -> CircularProgressIndicator(modifier = Modifier.size(ICON))

        MapDownloads.State.Failed ->
            Icon(painterResource(R.drawable.ic_error), contentDescription = null, tint = FAILED_COLOR)

        null ->
            if (isStored) {
                Icon(painterResource(R.drawable.ic_check), contentDescription = null, tint = STORED_COLOR)
            } else {
                Icon(painterResource(R.drawable.ic_download), contentDescription = null)
            }
    }
}

private fun statusText(context: Context, download: MapDownloads.State): String = when (download) {
    is MapDownloads.State.Downloading -> "${(download.progress * PERCENT).toInt()} %"
    MapDownloads.State.Checking -> "100 %"
    MapDownloads.State.Failed -> context.getString(R.string.downloader_status_failed)
}

@Composable
private fun DeleteMapDialog(
    map: LocalMap?,
    names: Map<String, String>,
    onDelete: (LocalMap) -> Unit,
    onDismiss: () -> Unit,
) {
    AlertDialog(
        visible = map != null,
        onDismissRequest = onDismiss,
        title = { Text(map?.let { names[it.id] ?: it.id }.orEmpty()) },
        text = { Text(stringResource(R.string.downloader_delete_map)) },
        confirmButton = {
            AlertDialogDefaults.ConfirmButton(onClick = {
                map?.let(onDelete)
                onDismiss()
            })
        },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = onDismiss) },
    )
}

// A note in a list, as the watchOS lists' secondary text.
@Composable
private fun PlainText(text: String) {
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
private fun rememberNames(state: AppState, ids: Collection<String>): Map<String, String> {
    var names by remember { mutableStateOf<Map<String, String>>(emptyMap()) }
    val missing = ids.filterNot { it in names }
    LaunchedEffect(missing) {
        if (missing.isNotEmpty()) {
            state.maps.withCatalog({ missing.associateWith { Catalog.node(it)?.name ?: it } }) { names = names + it }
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
private val PROGRESS = 32.dp
private val STORED_COLOR = Color(0xFF30D158)
private val FAILED_COLOR = Color(0xFFFF453A)
