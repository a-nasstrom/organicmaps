package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.FilledTonalButton
import androidx.wear.compose.material3.FilledTonalIconButton
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.library.Bookmark
import app.organicmaps.wear.library.Library
import app.organicmaps.wear.library.Track
import app.organicmaps.wear.protocol.WearBookmarkList
import app.organicmaps.wear.route.RouteType

/**
 * As the phone's bookmarks and tracks (BookmarksScreen in the watchOS app): the lists, each shown or hidden on the map
 * by its eye, the rest of the row opening it; then importing more from the phone.
 */
@Composable
internal fun BookmarksScreen(state: AppState, links: BookmarkLinks) {
    val library = state.library
    val entries = library.entries
    val listsTitle = stringResource(R.string.bookmark_lists)
    ListScreen(stringResource(R.string.bookmarks_and_tracks)) {
        if (entries.isNotEmpty()) {
            section(listsTitle)
            val allHidden = entries.none { it.isVisible }
            row { modifier, transformation ->
                FilledTonalButton(
                    onClick = { library.setAllVisible(allHidden) },
                    modifier = modifier,
                    transformation = transformation,
                    icon = {
                        IconSlot(EYE) {
                            val icon = if (allHidden) R.drawable.ic_visible else R.drawable.ic_hidden
                            Icon(painterResource(icon), contentDescription = null)
                        }
                    },
                    label = {
                        Marquee(
                            stringResource(
                                if (allHidden) R.string.bookmark_lists_show_all else R.string.bookmark_lists_hide_all,
                            ),
                        )
                    },
                )
            }
            entries.forEach { entry -> listRow(library, entry, links.collection) }
        }
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = links.phone,
                modifier = modifier,
                transformation = transformation,
                icon = { IconSlot(EYE) { Icon(painterResource(R.drawable.ic_import), contentDescription = null) } },
                label = { Marquee(stringResource(R.string.bookmarks_import)) },
            )
        }
    }
}

private fun ListRows.listRow(library: Library, entry: Library.Entry, onOpen: (Long) -> Unit) {
    val list = entry.collection
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = { onOpen(list.id) },
            modifier = modifier,
            transformation = transformation,
            // The eye shows or hides it, as on the phone.
            icon = {
                Box(
                    Modifier.size(EYE).clickable(role = Role.Switch) { library.setVisible(list.id, !entry.isVisible) },
                    contentAlignment = Alignment.Center,
                ) {
                    Icon(
                        painterResource(if (entry.isVisible) R.drawable.ic_visible else R.drawable.ic_hidden),
                        contentDescription = stringResource(if (entry.isVisible) R.string.hide else R.string.show),
                        tint = if (entry.isVisible) palette.primaryText else MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            },
            label = { Marquee(list.name) },
            secondaryLabel = { Counts(list.bookmarks.size, list.tracks.size) },
        )
    }
}

/** A list: shown or not, on the map, its bookmarks and tracks, its deletion asked first. */
@Composable
internal fun CollectionScreen(state: AppState, id: Long, links: BookmarkLinks) {
    val library = state.library
    val entry = library.find(id) ?: return
    val list = entry.collection
    var isDeleting by remember { mutableStateOf(false) }
    val bookmarksTitle = stringResource(R.string.bookmarks)
    val tracksTitle = stringResource(R.string.tracks_title)
    ListScreen(list.name) {
        toggle(R.string.show, entry.isVisible) { library.setVisible(id, it) }
        showOnMapRow {
            library.setVisible(id, true)
            state.model.showArea(list.latLons())
            links.map()
        }
        if (list.bookmarks.isNotEmpty()) section(bookmarksTitle)
        bookmarkRows(list.bookmarks) { links.bookmark(id, it) }
        if (list.tracks.isNotEmpty()) section(tracksTitle)
        trackRows(list.tracks) { links.track(id, it) }
        if (id != Library.MY_PLACES_ID) {
            row { modifier, transformation ->
                FilledTonalButton(
                    onClick = { isDeleting = true },
                    modifier = modifier,
                    transformation = transformation,
                    icon = {
                        IconSlot(THUMBNAIL) { Icon(painterResource(R.drawable.ic_delete), contentDescription = null) }
                    },
                    label = { Marquee(stringResource(R.string.delete_list)) },
                    colors = dangerButtonColors(),
                )
            }
        }
    }
    // A whole list by one tap: asked first.
    AlertDialog(
        visible = isDeleting,
        onDismissRequest = { isDeleting = false },
        title = { Marquee(list.name, style = MaterialTheme.typography.titleSmall) },
        text = { Text(stringResource(R.string.delete_list), textAlign = TextAlign.Center) },
        confirmButton = {
            AlertDialogDefaults.ConfirmButton(onClick = {
                isDeleting = false
                links.map()
                library.remove(id)
            })
        },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = { isDeleting = false }) },
    )
}

private fun ListRows.bookmarkRows(bookmarks: List<Bookmark>, onOpen: (Int) -> Unit) {
    bookmarks.forEachIndexed { index, bookmark ->
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = { onOpen(index) },
                modifier = modifier,
                transformation = transformation,
                icon = {
                    IconSlot(THUMBNAIL) { Box(Modifier.size(DOT).background(Color(bookmark.color), CircleShape)) }
                },
                label = { Marquee(bookmark.name.ifEmpty { "–" }) },
            )
        }
    }
}

private fun ListRows.trackRows(tracks: List<Track>, onOpen: (Int) -> Unit) {
    tracks.forEachIndexed { index, track ->
        row { modifier, transformation ->
            FilledTonalButton(
                onClick = { onOpen(index) },
                modifier = modifier,
                transformation = transformation,
                icon = { Outline(track.parts, Color(track.color), Modifier.size(THUMBNAIL)) },
                label = { Marquee(track.name.ifEmpty { "–" }) },
                secondaryLabel = { Marquee(PlaceTexts.distance(track.meters)) },
            )
        }
    }
}

/** A bookmark: on the map, a stop of the route planned, a route there by a way of travel. */
@Composable
internal fun BookmarkScreen(state: AppState, id: Long, index: Int, onMap: () -> Unit, onBack: () -> Unit) {
    val library = state.library
    val bookmark: Bookmark = library.find(id)?.collection?.bookmarks?.getOrNull(index) ?: return
    val navigator = state.navigator
    val toTitle = stringResource(R.string.p2p_to_here)
    var isDeleting by remember { mutableStateOf(false) }
    ListScreen(bookmark.name.ifEmpty { "–" }) {
        showOnMapRow {
            library.setVisible(id, true)
            state.model.show(bookmark.lat, bookmark.lon)
            onMap()
        }
        if (navigator.canAddStop) {
            row { modifier, transformation ->
                FilledTonalButton(
                    onClick = {
                        library.setVisible(id, true)
                        navigator.addStop(bookmark.name, bookmark.lat, bookmark.lon)
                        onMap()
                    },
                    modifier = modifier,
                    transformation = transformation,
                    icon = { Icon(painterResource(R.drawable.ic_route_add_stop), contentDescription = null) },
                    label = { Marquee(stringResource(R.string.placepage_add_stop)) },
                )
            }
        }
        if (navigator.canChangeRoute) {
            section(toTitle)
            plain {
                TypeButtons { type ->
                    library.setVisible(id, true)
                    navigator.changeType(type)
                    navigator.routeTo(bookmark.name, bookmark.lat, bookmark.lon)
                    onMap()
                }
            }
        }
        deleteRow { isDeleting = true }
    }
    DeleteDialog(isDeleting, bookmark.name, { isDeleting = false }) {
        isDeleting = false
        onBack()
        library.removeBookmark(id, index)
    }
}

/** A track to follow, its main use on the watch: its shape, length and how far it is, as the phone's place page. */
@Composable
internal fun TrackScreen(state: AppState, id: Long, index: Int, onMap: () -> Unit, onBack: () -> Unit) {
    val library = state.library
    val track: Track = library.find(id)?.collection?.tracks?.getOrNull(index) ?: return
    val navigator = state.navigator
    val followTitle = stringResource(R.string.navigate_track)
    var isDeleting by remember { mutableStateOf(false) }
    ListScreen(track.name.ifEmpty { "–" }) {
        plain {
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 20.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp, Alignment.CenterHorizontally),
            ) {
                Outline(track.parts, Color(track.color), Modifier.size(SHAPE), hasStart = true)
                Column {
                    Text(PlaceTexts.distance(track.meters), style = MaterialTheme.typography.titleMedium)
                    val (lat, lon) = state.model.myPosition() ?: (null to null)
                    if (lat != null && lon != null) {
                        track.metersFrom(lat, lon)?.let {
                            Marquee("\u27A4 " + PlaceTexts.distance(it), style = MaterialTheme.typography.bodySmall)
                        }
                    }
                }
            }
        }
        if (navigator.canChangeRoute) {
            section(followTitle)
            plain {
                TypeButtons { type ->
                    library.setVisible(id, true)
                    navigator.follow(track.latLons(), type, track.name)
                    onMap()
                }
            }
        }
        showOnMapRow {
            library.setVisible(id, true)
            state.model.showArea(track.latLons())
            onMap()
        }
        deleteRow { isDeleting = true }
    }
    DeleteDialog(isDeleting, track.name, { isDeleting = false }) {
        isDeleting = false
        onBack()
        library.removeTrack(id, index)
    }
}

// As the watchOS lists' swipe to delete: one bookmark or track, asked first.
private fun ListRows.deleteRow(onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            icon = { Icon(painterResource(R.drawable.ic_delete), contentDescription = null) },
            label = { Marquee(stringResource(R.string.delete)) },
            colors = dangerButtonColors(),
        )
    }
}

@Composable
private fun DeleteDialog(visible: Boolean, name: String, onDismiss: () -> Unit, onDelete: () -> Unit) {
    AlertDialog(
        visible = visible,
        onDismissRequest = onDismiss,
        title = { Marquee(name.ifEmpty { "–" }, style = MaterialTheme.typography.titleSmall) },
        text = { Text(stringResource(R.string.delete), textAlign = TextAlign.Center) },
        confirmButton = { AlertDialogDefaults.ConfirmButton(onClick = onDelete) },
        dismissButton = { AlertDialogDefaults.DismissButton(onClick = onDismiss) },
    )
}

private fun ListRows.showOnMapRow(onClick: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onClick,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(R.string.search_show_on_map)) },
        )
    }
}

// On foot or by bicycle, as the watchOS app's RouteTypeButtons.
@Composable
private fun TypeButtons(onType: (RouteType) -> Unit) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(6.dp, Alignment.CenterHorizontally),
    ) {
        RouteType.TRAVELLED.forEach { type ->
            FilledTonalIconButton(onClick = {
                onType(type)
            }) { Icon(painterResource(type.icon), contentDescription = null) }
        }
    }
}

private val EYE = 28.dp
private val DOT = 12.dp
private val THUMBNAIL = 30.dp
private val SHAPE = 48.dp

/**
 * The phone's lists to import, as the watchOS app's PhoneBookmarksScreen: each marked as there to take, on its way,
 * or on the watch; how to get files' tracks to the watch below.
 */
@Composable
internal fun PhoneBookmarksScreen(state: AppState) {
    val library = state.library
    var lists by remember { mutableStateOf<List<WearBookmarkList>?>(null) }
    var isAway by remember { mutableStateOf(false) }
    val asked = remember { mutableStateListOf<Long>() }
    val load = {
        isAway = false
        lists = null
        state.phone.lists { found -> if (found == null) isAway = true else lists = found }
    }
    LaunchedEffect(Unit) { load() }
    ListScreen(stringResource(R.string.bookmarks_import)) {
        val found = lists
        when {
            found != null -> found.forEach { list ->
                // Came while the screen is open, or there from before by its name.
                val isArrived = list.id in state.phone.arrived
                val isStored = isArrived || library.named(list.name) != null
                phoneRow(list, isStored = isStored, isAsked = list.id in asked && !isArrived) {
                    asked.add(list.id)
                    state.phone.ask(list.id) { isSent -> if (!isSent) asked.remove(list.id) }
                }
            }

            isAway -> awayRows(load)

            else -> plain { Progress() }
        }
        plain { Hint(stringResource(R.string.watch_import_hint_android)) }
    }
}

private fun ListRows.phoneRow(list: WearBookmarkList, isStored: Boolean, isAsked: Boolean, onAsk: () -> Unit) {
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onAsk,
            enabled = !isAsked,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(list.name) },
            secondaryLabel = { Counts(list.bookmarks, list.tracks) },
            icon = {
                when {
                    isAsked -> CircularProgressIndicator(Modifier.size(ICON))
                    isStored -> Icon(painterResource(R.drawable.ic_check), null, tint = palette.good)
                    else -> Icon(painterResource(R.drawable.ic_download), contentDescription = null)
                }
            },
        )
    }
}

// The phone is away: what to do, and trying again.
internal fun ListRows.awayRows(onRetry: () -> Unit) {
    plain {
        Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
            Icon(painterResource(R.drawable.ic_phone), contentDescription = null)
            Text(
                stringResource(R.string.watch_phone_not_reachable),
                textAlign = TextAlign.Center,
                style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(horizontal = 16.dp),
            )
        }
    }
    row { modifier, transformation ->
        FilledTonalButton(
            onClick = onRetry,
            modifier = modifier,
            transformation = transformation,
            label = { Marquee(stringResource(R.string.downloader_retry)) },
        )
    }
}

@Composable
internal fun Progress() {
    // As tall as a list's row, which takes its place: the rows above do not move when the lists come.
    Box(Modifier.fillMaxWidth().height(ROW), contentAlignment = Alignment.Center) {
        CircularProgressIndicator(Modifier.size(ICON))
    }
}

@Composable
internal fun Hint(text: String) {
    Text(
        text,
        textAlign = TextAlign.Center,
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        modifier = Modifier.fillMaxWidth().padding(horizontal = 20.dp),
    )
}

/** How many bookmarks and tracks a list has, as the phone shows them. */
@Composable
private fun Counts(bookmarks: Int, tracks: Int) {
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(3.dp)) {
        Icon(painterResource(R.drawable.ic_bookmarks), contentDescription = null, modifier = Modifier.size(COUNT_ICON))
        Text("$bookmarks", style = MaterialTheme.typography.bodySmall)
        Spacer(Modifier.size(4.dp))
        Icon(painterResource(R.drawable.ic_track), contentDescription = null, modifier = Modifier.size(COUNT_ICON))
        Text("$tracks", style = MaterialTheme.typography.bodySmall)
    }
}

private val ICON = 24.dp
private val ROW = 52.dp
private val COUNT_ICON = 12.dp
