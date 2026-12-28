package app.organicmaps.wear.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.wrapContentHeight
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
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextDirection
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.MaterialTheme
import app.organicmaps.wear.R
import kotlin.math.sqrt

/**
 * The bar along the very bottom of the screen, so that nothing is left empty under it and the map over it stays clear:
 * a lens on a round one, a strip on a square one, as high over the bottom as the rim leaves its lines their width.
 * Without [onClick] a touch on it stays there.
 */
@Composable
internal fun BoxScope.Lens(
    place: LensPlace,
    onClick: (() -> Unit)?,
    label: Int = R.string.details,
    modifier: Modifier = Modifier,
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
                .height(lensHeight(place.screen, isRound, place.lines))
                .overMap()
                .then(modifier)
                .graphicsLayer {
                    translationY = (1 - place.share()) * size.height
                    clip = true
                    this.shape = shape
                }.background(palette.panel.copy(alpha = ALPHA)),
        contentAlignment = Alignment.TopCenter,
    ) {
        Box(
            Modifier.padding(top = TEXT_TOP).fillMaxWidth(if (isRound) TEXT_WIDTH_SHARE else STRIP_TEXT_SHARE),
            contentAlignment = Alignment.TopCenter,
            content = content,
        )
    }
}

/** The line under the first, paler or of its own [color]. */
@Composable
internal fun LensBelow(text: String, color: Color? = null) {
    val style = MaterialTheme.typography.bodySmall.inLens()
    val shown = color ?: palette.primaryText.copy(alpha = MUTED_ALPHA)
    Box(Modifier.lineHeight(style)) { ClimbMarquee(text, style, shown) }
}

/** In the direction of its own words: the map around is from the left to the right in every language. */
internal fun TextStyle.inLens() = copy(textAlign = TextAlign.Center, textDirection = TextDirection.Content)

/** As high as the [style] says: the letters of some languages are higher, the line under them would leave the lens. */
@Composable
internal fun Modifier.lineHeight(style: TextStyle, lines: Int = 1): Modifier =
    height(with(LocalDensity.current) { style.lineHeight.toDp() } * lines).wrapContentHeight(unbounded = true)

/** Of a [Lens]: on a round screen its [lines] end where the chord is as wide as they are. */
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
private val STRIP_BOTTOM = 4.dp
