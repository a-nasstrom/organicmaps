package app.organicmaps.wear.ui

import android.text.format.Formatter
import androidx.compose.foundation.background
import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LinearProgressIndicator
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.map.MissingMap
import app.organicmaps.wear.maps.MapDownloads

/**
 * The place selected on the map in a card over it, as the phone's place page preview (PlaceCard in the watchOS app):
 * what it is called, its height and how far it is; a tap opens its page, the cross closes it.
 */
@Composable
internal fun PlaceCard(state: AppState, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val place = state.selection ?: return
    val facts =
        listOfNotNull(
            state.selectionElevation?.let(PlaceTexts::altitude),
            state.model.distanceTo(place.lat, place.lon)?.let(PlaceTexts::distance),
        ).joinToString(SEPARATOR)
    BottomCard(onClose = state::clearSelection, modifier = modifier, onOpen = onOpen) {
        CardTitle(state.selectionTitle)
        Subtitle(facts)
    }
}

/**
 * A region without a map on the watch in the middle of the screen, as the phone offers the country seen
 * (MissingMapCard in the watchOS app): its name and size, and to download it; its progress while it downloads. The
 * cross closes it, and the map stays usable around it.
 */
@Composable
internal fun MissingMapCard(
    map: MissingMap,
    download: MapDownloads.State?,
    onDownload: () -> Unit,
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val size = Formatter.formatShortFileSize(LocalContext.current, map.sizeBytes)
    val offered = download == null || download == MapDownloads.State.Failed
    BottomCard(
        onClose = onClose,
        modifier = modifier,
        action = { if (offered) DownloadButton(onDownload) },
    ) {
        CardTitle(map.name)
        when (download) {
            is MapDownloads.State.Downloading -> Progress(download.progress)
            MapDownloads.State.Checking -> Progress(1f)
            else -> Subtitle(size)
        }
    }
}

@Composable
private fun DownloadButton(onDownload: () -> Unit) {
    Box(
        modifier = Modifier.size(CLOSE_TARGET).clickable(role = Role.Button, onClick = onDownload),
        contentAlignment = Alignment.Center,
    ) {
        Icon(
            painterResource(R.drawable.ic_download),
            contentDescription = stringResource(R.string.downloader_download_map),
            tint = DOWNLOAD_COLOR,
            modifier = Modifier.size(DOWNLOAD_ICON),
        )
    }
}

/**
 * Without country maps on the watch, where to get them, in the middle of the map (NoMapsHint in the watchOS app): a
 * tap opens the maps.
 */
@Composable
internal fun NoMapsHint(onMaps: () -> Unit, modifier: Modifier = Modifier) {
    Text(
        stringResource(R.string.downloader_no_downloaded_maps_title),
        style = MaterialTheme.typography.bodySmall,
        color = Color.White,
        textAlign = TextAlign.Center,
        modifier =
            modifier
                .background(Color.Black.copy(alpha = HINT_ALPHA), RoundedCornerShape(CARD_CORNER))
                .clickable(role = Role.Button, onClick = onMaps)
                .padding(10.dp),
    )
}

// A card over the bottom of the map: a title running along its line rather than cut, a line under it, an action, the
// cross.
@Composable
private fun BottomCard(
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
    onOpen: (() -> Unit)? = null,
    action: @Composable () -> Unit = {},
    content: @Composable () -> Unit,
) {
    Row(
        modifier =
            modifier
                .background(Color.Black.copy(alpha = CARD_ALPHA), RoundedCornerShape(CARD_CORNER))
                .padding(start = 8.dp, end = 4.dp, top = 4.dp, bottom = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        val text = if (onOpen != null) Modifier.clickable(role = Role.Button, onClick = onOpen) else Modifier
        Column(modifier = Modifier.weight(1f).then(text)) { content() }
        action()
        Box(
            modifier = Modifier.size(CLOSE_TARGET).clickable(role = Role.Button, onClick = onClose),
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                painterResource(R.drawable.ic_close),
                contentDescription = stringResource(R.string.close),
                tint = Color.White,
                modifier =
                    Modifier
                        .background(Color.White.copy(alpha = CLOSE_ALPHA), CircleShape)
                        .padding(5.dp)
                        .size(18.dp),
            )
        }
    }
}

// A long name runs along its line, rather than cut.
@Composable
private fun CardTitle(text: String) {
    Text(
        text,
        // The watchOS footnote, 13 points: a usual name fits the small watch's card.
        style = MaterialTheme.typography.labelSmall,
        maxLines = 1,
        modifier = Modifier.basicMarquee(),
    )
}

@Composable
private fun Subtitle(text: String) {
    if (text.isEmpty()) return
    Text(
        text,
        style = MaterialTheme.typography.bodyExtraSmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

@Composable
private fun Progress(progress: Float) {
    LinearProgressIndicator(progress = { progress }, modifier = Modifier.padding(top = 6.dp, bottom = 2.dp))
}

private const val CARD_ALPHA = 0.8f
private const val HINT_ALPHA = 0.75f
private const val CLOSE_ALPHA = 0.15f
private val CARD_CORNER = 12.dp
private val CLOSE_TARGET = 40.dp
private val DOWNLOAD_ICON = 28.dp

// The watchOS green of the download arrow.
private val DOWNLOAD_COLOR = Color(0xFF30D158)
