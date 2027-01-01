package app.organicmaps.wear.ui

import androidx.compose.runtime.withFrameMillis
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.drawscope.ContentDrawScope
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.layout.IntrinsicMeasurable
import androidx.compose.ui.layout.IntrinsicMeasureScope
import androidx.compose.ui.layout.Measurable
import androidx.compose.ui.layout.MeasureResult
import androidx.compose.ui.layout.MeasureScope
import androidx.compose.ui.node.CompositionLocalConsumerModifierNode
import androidx.compose.ui.node.DrawModifierNode
import androidx.compose.ui.node.LayoutModifierNode
import androidx.compose.ui.node.ModifierNodeElement
import androidx.compose.ui.node.currentValueOf
import androidx.compose.ui.node.invalidateDraw
import androidx.compose.ui.node.invalidateMeasurement
import androidx.compose.ui.node.requireDensity
import androidx.compose.ui.platform.InspectorInfo
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.constrainWidth
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

/**
 * A line wider than its room runs once round to its start again, where it stays: a line running on and on costs as much
 * as a moving map. It runs again when it is back in view, with other [words] and after the screen was dark. Not
 * Compose's basicMarquee: that one starts anew at each change of the width, by any digit of a distance. It begins at
 * the right where its text [isRtl], whatever the screen around.
 */
internal fun Modifier.runRound(words: String, isRtl: Boolean) = this then MarqueeRunElement(words, isRtl)

/** What tells a text from another: a distance or a percent that only counts on does not run each time. */
internal fun wordsOf(text: String): String = text.filter(Char::isLetter)

private data class MarqueeRunElement(private val words: String, private val isRtl: Boolean) :
    ModifierNodeElement<MarqueeRunNode>() {
    override fun create() = MarqueeRunNode(words, isRtl)

    override fun update(node: MarqueeRunNode) = node.update(words, isRtl)

    override fun InspectorInfo.inspectableProperties() {
        name = "runRound"
        properties["words"] = words
        properties["isRtl"] = isRtl
    }
}

private class MarqueeRunNode(private var words: String, private var isRtl: Boolean) :
    Modifier.Node(),
    LayoutModifierNode,
    DrawModifierNode,
    CompositionLocalConsumerModifierNode {
    private var lineWidth = 0
    private var roomWidth = 0
    private var shift = 0f
    private var round: Job? = null

    private val overflows get() = lineWidth > roomWidth

    // From the line's start to its second copy's.
    private val roundWidth get() = lineWidth + roomWidth * GAP_SHARE

    fun update(words: String, isRtl: Boolean) {
        if (this.words == words && this.isRtl == isRtl) return
        this.words = words
        this.isRtl = isRtl
        invalidateMeasurement()
        restart()
    }

    override fun onAttach() = restart()

    override fun onDetach() {
        shift = 0f
    }

    private fun restart() {
        round?.cancel()
        round = if (overflows) coroutineScope.launch { runEachTimeShown() } else null
    }

    private suspend fun runEachTimeShown() =
        currentValueOf(LocalLifecycleOwner).lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
            shiftTo(0f)
            delay(PAUSE_MS)
            val pxPerMs = with(requireDensity()) { SPEED.toPx() } / MS_PER_S
            val start = withFrameMillis { it }
            while (shift < roundWidth) shiftTo(withFrameMillis { it - start } * pxPerMs)
            shiftTo(0f)
        }

    private fun shiftTo(new: Float) {
        shift = new
        invalidateDraw()
    }

    override fun MeasureScope.measure(measurable: Measurable, constraints: Constraints): MeasureResult {
        val line = measurable.measure(constraints.copy(maxWidth = Constraints.Infinity))
        val overflowed = overflows
        lineWidth = line.width
        roomWidth = constraints.constrainWidth(line.width)
        if (overflows != overflowed) restart()
        return layout(roomWidth, line.height) { line.place(if (isRtl) roomWidth - lineWidth else 0, 0) }
    }

    override fun IntrinsicMeasureScope.minIntrinsicWidth(measurable: IntrinsicMeasurable, height: Int) = 0

    override fun IntrinsicMeasureScope.maxIntrinsicWidth(measurable: IntrinsicMeasurable, height: Int) =
        measurable.maxIntrinsicWidth(height)

    override fun IntrinsicMeasureScope.minIntrinsicHeight(measurable: IntrinsicMeasurable, width: Int) =
        measurable.minIntrinsicHeight(Constraints.Infinity)

    override fun IntrinsicMeasureScope.maxIntrinsicHeight(measurable: IntrinsicMeasurable, width: Int) =
        measurable.maxIntrinsicHeight(Constraints.Infinity)

    // Drawn in the line's own place, not in the room's.
    override fun ContentDrawScope.draw() {
        if (!overflows) return drawContent()
        val way = if (isRtl) 1 else -1
        val left = if (isRtl) (lineWidth - roomWidth).toFloat() else 0f
        clipRect(left = left, right = left + roomWidth) {
            translate(left = way * shift) { this@draw.drawContent() }
            if (shift > 0) translate(left = way * (shift - roundWidth)) { this@draw.drawContent() }
        }
    }

    private companion object {
        val SPEED = 30.dp
        const val PAUSE_MS = 2000L
        const val MS_PER_S = 1000

        /** Of the room, between the line and its second copy, as in Compose's. */
        const val GAP_SHARE = 1f / 3
    }
}
