package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path

/**
 * Draws a mark of the core's [parts], one over another as watchOS does; they are read again only for another view or
 * another of the mark's two kinds. For one thread only.
 */
internal class MarkPartsPainter(
    private val density: Float,
    private val parts: (view: Int, kind: Boolean) -> ByteArray,
) {
    private class Part(val path: Path, val paint: Paint)

    private var drawn = emptyList<Part>()
    private var shown: Pair<View, Boolean>? = null

    /** The point the mark tells is [at] x and y in pixels, the mark turned around it by [degrees] clockwise. */
    fun draw(canvas: Canvas, view: View, kind: Boolean, at: Pair<Float, Float>, degrees: Float = 0f) {
        val wanted = view to kind
        if (wanted != shown) {
            shown = wanted
            drawn = PickMarkPart.read(parts(view.ordinal, kind)).map(::part)
        }
        canvas.save()
        canvas.translate(at.first, at.second)
        canvas.rotate(degrees)
        canvas.scale(density, density)
        for (part in drawn) canvas.drawPath(part.path, part.paint)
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
