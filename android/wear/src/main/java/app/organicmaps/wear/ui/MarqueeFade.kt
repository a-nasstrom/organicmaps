package app.organicmaps.wear.ui

import androidx.compose.foundation.layout.padding
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Paint
import androidx.compose.ui.graphics.drawscope.ContentDrawScope
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.Measurable
import androidx.compose.ui.layout.MeasureResult
import androidx.compose.ui.layout.MeasureScope
import androidx.compose.ui.layout.findRootCoordinates
import androidx.compose.ui.node.CompositionLocalConsumerModifierNode
import androidx.compose.ui.node.DrawModifierNode
import androidx.compose.ui.node.GlobalPositionAwareModifierNode
import androidx.compose.ui.node.LayoutModifierNode
import androidx.compose.ui.node.ModifierNodeElement
import androidx.compose.ui.node.currentValueOf
import androidx.compose.ui.node.invalidateDraw
import androidx.compose.ui.platform.InspectorInfo
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.offset
import kotlin.math.abs
import kotlin.math.sqrt

/**
 * A running line fades out at its ends rather than being cut there, and at the rim of a round screen where that comes
 * first. At its start, the right one where the text [isRtl], it fades in a margin of its own beside the line: its first
 * letter is whole before it runs.
 */
internal fun Modifier.marqueeFade(isRtl: Boolean, line: Modifier.() -> Modifier) =
    this.then(MarqueeFadeElement(isRtl)).line().padding(horizontal = FADE)

/** From the side of a round screen of this [diameter] to its rim at the height [y]. */
internal fun rimInset(y: Float, diameter: Float): Float {
    val radius = diameter / 2
    val fromMiddle = abs(y - radius)
    return radius - sqrt((radius * radius - fromMiddle * fromMiddle).coerceAtLeast(0f))
}

private val FADE = 6.dp

private data class MarqueeFadeElement(private val isRtl: Boolean) : ModifierNodeElement<MarqueeFadeNode>() {
    override fun create() = MarqueeFadeNode(isRtl)

    override fun update(node: MarqueeFadeNode) = node.update(isRtl)

    override fun InspectorInfo.inspectableProperties() {
        name = "marqueeFade"
        properties["isRtl"] = isRtl
    }
}

private class MarqueeFadeNode(private var isRtl: Boolean) :
    Modifier.Node(),
    LayoutModifierNode,
    DrawModifierNode,
    GlobalPositionAwareModifierNode,
    CompositionLocalConsumerModifierNode {
    private var isRunning = false

    // How far the rim comes into the line from its left and right ends. None for most lines, which are not drawn again
    // while the list scrolls.
    private var rimLeft = 0f
    private var rimRight = 0f

    fun update(isRtl: Boolean) {
        if (this.isRtl == isRtl) return
        this.isRtl = isRtl
        invalidateDraw()
    }

    override fun MeasureScope.measure(measurable: Measurable, constraints: Constraints): MeasureResult {
        val fade = FADE.roundToPx()
        val withMargins = constraints.offset(horizontal = 2 * fade)
        val runs = measurable.maxIntrinsicWidth(withMargins.maxHeight) > withMargins.maxWidth
        if (runs != isRunning) {
            isRunning = runs
            invalidateDraw()
        }
        val placeable = measurable.measure(withMargins)
        return layout(placeable.width - 2 * fade, placeable.height) { placeable.place(-fade, 0) }
    }

    override fun onGloballyPositioned(coordinates: LayoutCoordinates) {
        if (!currentValueOf(LocalConfiguration).isScreenRound || coordinates.size.width == 0) return
        val root = coordinates.findRootCoordinates()
        val line = root.localBoundingBoxOf(coordinates, clipBounds = false)
        // The lists shrink their rows toward the top and the bottom.
        val scale = line.width / coordinates.size.width
        if (scale == 0f) return
        val inset = rimInset(line.center.y, root.size.height.toFloat())
        val left = ((inset - line.left) / scale).coerceAtLeast(0f)
        val right = ((line.right - (root.size.width - inset)) / scale).coerceAtLeast(0f)
        if (left == rimLeft && right == rimRight) return
        rimLeft = left
        rimRight = right
        if (isRunning) invalidateDraw()
    }

    // Drawn in what this node lays out: the line with its margins.
    override fun ContentDrawScope.draw() {
        if (!isRunning) return drawContent()
        val fade = FADE.toPx()
        val left = if (rimLeft == 0f && !isRtl) 0f else fade + rimLeft
        val right = size.width - if (rimRight == 0f && isRtl) 0f else fade + rimRight
        val canvas = drawContext.canvas
        canvas.saveLayer(Rect(Offset.Zero, size), Paint())
        drawContent()
        keep(clearAt = left, wholeAt = left + fade)
        keep(clearAt = right, wholeAt = right - fade)
        canvas.restore()
    }

    private fun ContentDrawScope.keep(clearAt: Float, wholeAt: Float) = drawRect(
        Brush.horizontalGradient(listOf(Color.Transparent, Color.Black), startX = clearAt, endX = wholeAt),
        blendMode = BlendMode.DstIn,
    )
}
