package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.absolutePadding
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.AbsoluteAlignment
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import app.organicmaps.wear.R
import app.organicmaps.wear.map.PickedPoint

/**
 * What is under the mark in the middle of the map and how far, while a point is chosen (PickPlate in the watchOS app):
 * a tap opens its card, with the route there and the rest; it is the screen's main action. Over the bottom of the
 * round screen as the cards, beside the panel in the map's part.
 */
@Composable
internal fun BoxScope.PickPlate(state: AppState, panelWidth: Dp, screenWidth: Dp, bottom: Dp) {
    val picked = state.model.picking.picked
    val title = pickedTitle(picked)
    val take = { if (picked != null) state.takePicked(picked, title) }
    val main = rememberMainAction(R.string.details, take)
    val isBesidePanel = panelWidth > 0.dp
    val side = screenWidth * SIDE_SHARE
    val left = if (isBesidePanel) maxOf(side, panelWidth + PANEL_GAP) else side
    Row(
        modifier =
            Modifier
                // The panel is at the left in every language.
                .align(AbsoluteAlignment.BottomRight)
                .absolutePadding(right = side, bottom = bottom)
                .width(screenWidth - side - left)
                .then(main.modifier)
                .barTarget(RoundedCornerShape(MAP_CARD_CORNER), R.string.details, picked != null, take)
                .overMap()
                .heightIn(min = MIN_HEIGHT)
                .background(palette.panel.copy(alpha = MAP_CARD_ALPHA))
                .padding(horizontal = if (isBesidePanel) 8.dp else 12.dp, vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            FittingMarquee(title, MaterialTheme.typography.labelSmall, palette.primaryText)
            // Its line is kept until the first answer.
            val detail = picked?.detail ?: " "
            // Without the position the coordinates.
            val hasDistance = picked != null && state.model.myPosition() != null
            val told = if (hasDistance) LocalContext.current.named(R.string.placepage_distance, detail) else detail
            Box(Modifier.said(told)) {
                FittingMarquee(
                    detail,
                    MaterialTheme.typography.bodyExtraSmall,
                    MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        }
        if (!isBesidePanel) {
            Icon(
                painterResource(R.drawable.ic_chevron_right),
                contentDescription = null,
                tint = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.size(CHEVRON),
            )
        }
    }
}

// What is under the mark, in words, also before the first answer.
@Composable
private fun pickedTitle(picked: PickedPoint?): String = when {
    picked != null && picked.name.isNotEmpty() -> picked.name
    picked?.kind == PickedPoint.Kind.JUNCTION -> stringResource(R.string.watch_junction)
    picked?.kind == PickedPoint.Kind.DIRECTION -> stringResource(R.string.watch_direction)
    else -> stringResource(R.string.core_placepage_unknown_place)
}

// The cards' 70 % of the width, in the middle.
private const val SIDE_SHARE = 0.15f
private val PANEL_GAP = 4.dp
private val MIN_HEIGHT = 40.dp
private val CHEVRON = 18.dp
