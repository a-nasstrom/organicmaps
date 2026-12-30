package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.GraphicsLayerScope
import androidx.compose.ui.graphics.TransformOrigin
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.onPlaced
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.wear.compose.foundation.LocalReduceMotion
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnItemScope
import androidx.wear.compose.foundation.lazy.TransformingLazyColumnItemScrollProgress
import androidx.wear.compose.material3.ScreenScaffoldDefaults
import androidx.wear.compose.material3.lazy.ResponsiveTransformationSpec
import androidx.wear.compose.material3.lazy.TransformationSpec
import androidx.wear.compose.material3.lazy.TransformationVariableSpec
import androidx.wear.compose.material3.lazy.rememberTransformationSpec
import kotlin.math.ceil
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sqrt

/**
 * How much smaller a box is drawn for a round screen to hold it at its height, 1 when it fits as it is. In radii of
 * the screen from its center, y down: the box is as wide to both sides, its edge nearer to the center stays where it
 * is and [corner] is the radius of its corners.
 */
internal fun fitInCircle(halfWidth: Float, top: Float, bottom: Float, corner: Float = 0f): Float {
    val near = max(0f, if (top + bottom >= 0) top else -bottom)
    val height = max(bottom, -top) - near
    // The center of the outer corner's circle, from the middle of the near edge, is x, y before the scale s:
    // (s x)² + (near + s y)² = (1 - s corner)²
    val x = halfWidth - corner
    val y = height - corner
    val a = x * x + y * y - corner * corner
    val b = near * y + corner
    val c = near * near - 1
    if (c >= 0) return MIN_SCALE
    // Smaller than the circle in any place: no edge reaches the rim.
    if (a + 2 * b + c <= 0) return 1f
    return ((sqrt(b * b - a * c) - b) / a).coerceIn(MIN_SCALE, 1f)
}

/**
 * The margins the system gives a list, shares of the screen. On a round one they stay these shares of the watch where
 * all is drawn smaller; a square one has no use for more of them. [top] is another share, [bottom] what the main answer
 * takes there.
 */
@Composable
internal fun listPadding(top: Float? = null, bottom: Dp? = null): PaddingValues {
    val system = ScreenScaffoldDefaults.contentPadding
    val configuration = LocalConfiguration.current
    val scale = if (configuration.isScreenRound) 1.dp.ofWatch() / 1.dp else 1f
    val side = system.calculateLeftPadding(LayoutDirection.Ltr) * scale
    return PaddingValues(
        start = side,
        top = (top?.let { (configuration.screenHeightDp * it).dp } ?: system.calculateTopPadding()) * scale,
        end = side,
        bottom = bottom ?: (system.calculateBottomPadding() * scale),
    )
}

/**
 * How the rows of a list change toward its top and bottom: as the system's, and on a round screen never wider than
 * the circle is there. The system narrows them the same on any shape, so that on a small watch their corners and the
 * first letters were cut.
 */
@Composable
internal fun rememberRowSpec(): TransformationSpec {
    val moving = rememberTransformationSpec()
    val configuration = LocalConfiguration.current
    if (!configuration.isScreenRound) return moving
    // Without the animations the system leaves the rows as they are, and cut; the circle is still there.
    val system = if (LocalReduceMotion.current) STILL else moving
    val radius = (configuration.screenWidthDp / 2f).dp.ofWatch()
    val halfWidth = 1 - listPadding().calculateLeftPadding(LayoutDirection.Ltr) / radius
    return remember(system, halfWidth, radius) { RoundRowSpec(system, halfWidth, ROW_CORNER / radius) }
}

private val STILL =
    TransformationVariableSpec(1f).let {
        ResponsiveTransformationSpec.smallScreen(containerAlpha = it, contentAlpha = it, scale = it)
    }

private class RoundRowSpec(
    private val system: TransformationSpec,
    private val halfWidth: Float,
    private val corner: Float,
) : TransformationSpec by system {
    override fun getTransformedHeight(
        measuredHeight: Int,
        scrollProgress: TransformingLazyColumnItemScrollProgress,
    ): Int = min(
        system.getTransformedHeight(measuredHeight, scrollProgress),
        ceil(measuredHeight * fit(scrollProgress)).toInt(),
    )

    override fun GraphicsLayerScope.applyContainerTransformation(
        scrollProgress: TransformingLazyColumnItemScrollProgress,
    ) {
        with(system) { applyContainerTransformation(scrollProgress) }
        val fit = fit(scrollProgress)
        if (fit >= scaleX) return
        scaleX = fit
        scaleY = fit
        // At the top of the height it takes in the list, as the system's.
        translationY = -size.height * (1 - fit) / 2
    }

    private fun fit(progress: TransformingLazyColumnItemScrollProgress): Float {
        if (progress.isUnspecified) return 1f
        val top = fromCenter(progress.topOffsetFraction)
        val bottom = fromCenter(progress.bottomOffsetFraction)
        return fitInCircle(halfWidth, top, bottom, min(corner, (bottom - top) / 2))
    }
}

private fun fromCenter(fraction: Float) = 2 * fraction - 1

/** An item of a list whose lines keep within the round screen each by itself (Modifier.withinScreen). */
@Composable
internal fun TransformingLazyColumnItemScope.LinesItem(content: @Composable () -> Unit) {
    if (!LocalConfiguration.current.isScreenRound) return content()
    val density = LocalDensity.current
    val radius = with(density) { (LocalConfiguration.current.screenWidthDp / 2f).dp.ofWatch().toPx() }
    val item = remember(this, radius) { RoundItem(this, radius) }
    CompositionLocalProvider(LocalRoundItem provides item) {
        Box(Modifier.onPlaced { item.coordinates = it }) { content() }
    }
}

private class RoundItem(private val scope: TransformingLazyColumnItemScope, val radius: Float) {
    var coordinates: LayoutCoordinates? = null

    /** In radii below the screen's center; read from the list's state, so that a layer follows its scroll. */
    fun top(layer: GraphicsLayerScope): Float? =
        with(scope) { layer.scrollProgress }.takeIf { it.isSpecified }?.let { fromCenter(it.topOffsetFraction) }
}

private val LocalRoundItem = compositionLocalOf<RoundItem?> { null }

/**
 * A line of a list's item without a surface of the system's: drawn smaller near the rim of a round screen, so that it
 * is not cut there, its [corner]s round. Outside a list and on a square screen, as it is.
 */
internal fun Modifier.withinScreen(corner: Dp = 0.dp): Modifier = composed {
    val item = LocalRoundItem.current ?: return@composed this
    val line = remember(item) { arrayOf(Offset.Zero) }
    onPlaced { placed -> item.coordinates?.let { line[0] = it.localPositionOf(placed, Offset.Zero) } }
        .graphicsLayer {
            val itemTop = item.top(this) ?: return@graphicsLayer
            val itemWidth = item.coordinates?.size?.width ?: return@graphicsLayer
            if (size.minDimension <= 0) return@graphicsLayer
            val radius = item.radius
            // The items are in the middle of the screen.
            val middle = itemWidth / 2f - line[0].x
            val top = itemTop + line[0].y / radius
            val bottom = top + size.height / radius
            val scale = fitInCircle(max(middle, size.width - middle) / radius, top, bottom, corner.toPx() / radius)
            scaleX = scale
            scaleY = scale
            transformOrigin = TransformOrigin(middle / size.width, (-top / (bottom - top)).coerceIn(0f, 1f))
        }
}

// Of the system's buttons (the shape large).
private val ROW_CORNER = 26.dp

// What is smaller is mostly out of the screen.
private const val MIN_SCALE = 0.5f
