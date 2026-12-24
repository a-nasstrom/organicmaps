package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import androidx.compose.ui.geometry.Offset
import app.organicmaps.wear.core.WearMapNative

/** Where the mark of the point being chosen stands, in pixels, and whether it is on something. */
internal class PickMark(val x: Float, val y: Float, val hasTarget: Boolean) {
    companion object {
        /** In the middle of what is seen of the map, as the ring of scale's: x and y in pixels. */
        fun place(widthPx: Int, heightPx: Int, isRound: Boolean, panelWidth: Double): Offset {
            val (x, y) =
                WearMapNative.nativeScaleRingRoom(widthPx, heightPx, isRound, panelWidth, followed = null)
            return Offset(x.toFloat(), y.toFloat())
        }
    }
}

/** Draws the core's mark, its parts one over another as watchOS does. Render thread only. */
internal class PickMarkPainter(private val density: Float) {
    private class Part(val path: Path, val paint: Paint)

    private var parts = emptyList<Part>()
    private var shown: Pair<View, Boolean>? = null

    fun draw(canvas: Canvas, mark: PickMark, view: View) {
        val wanted = view to mark.hasTarget
        if (wanted != shown) {
            shown = wanted
            parts = PickMarkPart.read(WearMapNative.nativePickMark(view.ordinal, mark.hasTarget)).map(::part)
        }
        canvas.save()
        canvas.translate(mark.x, mark.y)
        canvas.scale(density, density)
        for (part in parts) canvas.drawPath(part.path, part.paint)
        canvas.restore()
    }

    private fun part(source: PickMarkPart): Part {
        val path = Path()
        val points = source.points
        for (i in points.indices step 2) {
            if (i == 0) path.moveTo(points[i], points[i + 1]) else path.lineTo(points[i], points[i + 1])
        }
        path.close()
        val paint =
            Paint(Paint.ANTI_ALIAS_FLAG).apply {
                color = source.color
                style = if (source.width > 0) Paint.Style.STROKE else Paint.Style.FILL
                strokeWidth = source.width
                strokeJoin = Paint.Join.ROUND
            }
        return Part(path, paint)
    }
}
