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
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.map.MissingMap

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
    BottomCard(state.selectionTitle, facts, onOpen, state::clearSelection, modifier)
}

/**
 * A region without a map on the watch in the middle of the screen, as the phone offers the country seen
 * (MissingMapCard in the watchOS app): its name and size; the download comes with the watch's downloads (W2.1).
 * The cross closes it, and the map stays usable around it.
 */
@Composable
internal fun MissingMapCard(map: MissingMap, onClose: () -> Unit, modifier: Modifier = Modifier) {
    val size = Formatter.formatShortFileSize(LocalContext.current, map.sizeBytes)
    BottomCard(map.name, size, onOpen = null, onClose = onClose, modifier = modifier)
}

/** Without country maps on the watch, where to get them, in the middle of the map (NoMapsHint in the watchOS app). */
@Composable
internal fun NoMapsHint(modifier: Modifier = Modifier) {
    Text(
        stringResource(R.string.downloader_no_downloaded_maps_title),
        style = MaterialTheme.typography.bodySmall,
        color = Color.White,
        textAlign = TextAlign.Center,
        modifier =
            modifier
                .background(Color.Black.copy(alpha = HINT_ALPHA), RoundedCornerShape(CARD_CORNER))
                .padding(10.dp),
    )
}

// A card over the bottom of the map: a title running along its line rather than cut, a line under it, the cross.
@Composable
private fun BottomCard(
    title: String,
    subtitle: String,
    onOpen: (() -> Unit)?,
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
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
        Column(modifier = Modifier.weight(1f).then(text)) {
            Text(
                title,
                // The watchOS footnote, 13 points: a usual name fits the small watch's card.
                style = MaterialTheme.typography.labelSmall,
                maxLines = 1,
                modifier = Modifier.basicMarquee(),
            )
            if (subtitle.isNotEmpty()) {
                Text(
                    subtitle,
                    style = MaterialTheme.typography.bodyExtraSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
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

private const val CARD_ALPHA = 0.8f
private const val HINT_ALPHA = 0.75f
private const val CLOSE_ALPHA = 0.15f
private val CARD_CORNER = 12.dp
private val CLOSE_TARGET = 40.dp
