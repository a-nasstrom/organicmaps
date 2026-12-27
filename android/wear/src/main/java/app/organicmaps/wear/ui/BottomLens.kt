package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.GenericShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathOperation
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import kotlin.math.sqrt

/**
 * The bar along the very bottom of a [screen] so wide, so that nothing is left empty under it and the map over it stays
 * clear: a lens on a round one, a strip on a square one; a line inside and another under it, as high over the bottom as
 * the rim leaves them their width. For what is planned or shown: an outing's numbers are in the panel beside the map
 * (SidePanelView).
 */
@Composable
internal fun BoxScope.BottomLens(
    screen: Dp,
    onClick: () -> Unit,
    below: String? = null,
    label: Int = R.string.details,
    content: @Composable RowScope.() -> Unit,
) {
    Lens(screen, lines = if (below == null) 1 else 2, onClick, label) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(SPACING),
                content = content,
            )
            below?.let { LensBelow(it) }
        }
    }
}

/** The bar itself, for so many [lines]; without [onClick] a touch on it stays there. */
@Composable
internal fun BoxScope.Lens(
    screen: Dp,
    lines: Int,
    onClick: (() -> Unit)?,
    label: Int = R.string.details,
    content: @Composable BoxScope.() -> Unit,
) {
    val isRound = LocalConfiguration.current.isScreenRound
    val shape = if (isRound) LENS else RectangleShape
    val touches =
        if (onClick == null) Modifier.clip(shape).keepTouches() else Modifier.barTarget(shape, label, onClick = onClick)
    Box(
        modifier =
            Modifier
                .align(Alignment.BottomCenter)
                .fillMaxWidth()
                .then(touches)
                .height(lensHeight(screen, isRound, lines))
                .overMap()
                .background(palette.panel.copy(alpha = ALPHA)),
        contentAlignment = Alignment.TopCenter,
    ) {
        Box(
            Modifier.padding(top = TEXT_TOP).fillMaxWidth(if (isRound) TEXT_WIDTH_SHARE else STRIP_TEXT_SHARE),
            contentAlignment = Alignment.TopCenter,
            content = content,
        )
    }
}

/** The line under the first, paler. */
@Composable
internal fun LensBelow(text: String) = FittingMarquee(
    text,
    MaterialTheme.typography.bodySmall.copy(textAlign = TextAlign.Center),
    palette.primaryText.copy(alpha = MUTED_ALPHA),
)

@Composable
internal fun LensDistance(meters: Double) = Text(
    PlaceTexts.distance(meters),
    style = MaterialTheme.typography.titleSmall,
    fontWeight = FontWeight.SemiBold,
    maxLines = 1,
)

/** Of a [BottomLens]: on a round screen its [lines] end where the chord is as wide as they are. */
internal fun lensHeight(screen: Dp, isRound: Boolean, lines: Int): Dp {
    val text = TEXT_TOP + LENS_LINE * lines
    if (!isRound) return text + STRIP_BOTTOM
    val radius = screen / 2
    return text + radius * (1 - sqrt(1 - TEXT_WIDTH_SHARE * TEXT_WIDTH_SHARE))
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

// The radius of its upper arc in the screen's widths.
private const val UPPER_RADIUS = 0.8f
private const val TEXT_WIDTH_SHARE = 0.52f
private const val STRIP_TEXT_SHARE = 0.9f
private const val ALPHA = 0.8f
private const val MUTED_ALPHA = 0.75f
private val TEXT_TOP = 5.dp

// A little less than the lines themselves: what is under their letters may be beyond the rim.
internal val LENS_LINE = 16.dp
private val SPACING = 6.dp
private val STRIP_BOTTOM = 4.dp
