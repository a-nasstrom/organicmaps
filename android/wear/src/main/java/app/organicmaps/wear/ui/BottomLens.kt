package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.GenericShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathOperation
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R

/**
 * The bar of the round screen: a lens along its very bottom, so that nothing is left empty under it and the map over it
 * stays clear; a line inside and a short one under it, where the rim is narrower. The planned route's length and what
 * is left of it are there both.
 */
@Composable
internal fun BottomLens(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    below: String? = null,
    /** The screen's main action is to open it. */
    isMain: Boolean = false,
    content: @Composable RowScope.() -> Unit,
) {
    val main = if (isMain) rememberMainAction(R.string.details, onClick).modifier else Modifier
    Box(
        modifier =
            modifier
                .then(main)
                .fillMaxWidth()
                .fillMaxHeight(HEIGHT_SHARE)
                .overMap()
                .clip(LENS)
                .background(palette.panel.copy(alpha = ALPHA))
                .clickable(role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.TopCenter,
    ) {
        Column(
            modifier = Modifier.padding(top = TEXT_TOP).fillMaxWidth(TEXT_WIDTH_SHARE),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                content = content,
            )
            below?.let {
                Text(
                    it,
                    style = MaterialTheme.typography.bodySmall,
                    color = palette.primaryText.copy(alpha = MUTED_ALPHA),
                    maxLines = 1,
                )
            }
        }
    }
}

/** A distance and, smaller, the climbing on it. */
@Composable
internal fun LensDistance(meters: Double, ascent: Double?, isCurrent: Boolean = true) {
    // Without a position for a while the distance is the last one known: dimmed.
    val color = if (isCurrent) Color.Unspecified else palette.primaryText.copy(alpha = STALE_ALPHA)
    Text(
        PlaceTexts.distance(meters),
        style = MaterialTheme.typography.titleSmall,
        fontWeight = FontWeight.SemiBold,
        color = color,
        maxLines = 1,
    )
    if (ascent != null && ascent > 0) {
        Text(
            "↗ " + PlaceTexts.altitudeValue(ascent),
            style = MaterialTheme.typography.bodySmall,
            color = color,
            maxLines = 1,
        )
    }
}

// The bottom of the round screen under an arc bulging up, in the lens's own box.
private val LENS =
    GenericShape { size, _ ->
        val screen = size.width
        val rim = Path().apply { addOval(Rect(0f, size.height - screen, screen, size.height)) }
        val radius = screen * UPPER_RADIUS
        val cap = Path().apply { addOval(Rect(Offset(screen / 2, radius), radius)) }
        addPath(Path.combine(PathOperation.Intersect, rim, cap))
    }

// Its share of the screen's height; the radius of its upper arc in the screen's widths.
private const val HEIGHT_SHARE = 0.21f
private const val UPPER_RADIUS = 1.1f
private const val TEXT_WIDTH_SHARE = 0.56f
private const val ALPHA = 0.8f
private const val MUTED_ALPHA = 0.75f
private const val STALE_ALPHA = 0.45f
private val TEXT_TOP = 7.dp
