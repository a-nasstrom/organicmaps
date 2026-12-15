package app.organicmaps.wear.map

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.DashPathEffect
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Rasterizes a tile's display list from the core (WriteDisplayList in WearMap.cpp) into an opaque bitmap, as the
 * CoreGraphics backend does on watchOS. A tile is drawn once and never changed, so the hardware canvas uploads
 * it once. Used on the render thread only: paints and paths are reused.
 */
internal class TileRasterizer {
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val stroke = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val shadePaint = Paint(Paint.FILTER_BITMAP_FLAG)
    private val path = Path()
    private val shadeRect = RectF()
    private val lineStyles = LineStyleReader()

    fun rasterize(bytes: ByteArray): Bitmap {
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val background = buffer.int
        val size = buffer.int
        val bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        canvas.drawColor(background)
        repeat(buffer.int) {
            when (buffer.get().toInt()) {
                AREA -> drawArea(canvas, buffer)
                LINE -> drawLine(canvas, buffer)
                else -> drawShade(canvas, buffer, size)
            }
        }
        return bitmap
    }

    // All triangles of an area are one nonzero-winding path, so anti-aliasing shows no seams between them.
    private fun drawArea(canvas: Canvas, buffer: ByteBuffer) {
        fill.color = buffer.int
        path.rewind()
        val triangles = buffer.int
        repeat(triangles / 3) {
            path.moveTo(buffer.float, buffer.float)
            path.lineTo(buffer.float, buffer.float)
            path.lineTo(buffer.float, buffer.float)
            path.close()
        }
        canvas.drawPath(path, fill)

        val segments = buffer.int
        if (segments == 0) return
        path.rewind()
        repeat(segments / 2) {
            path.moveTo(buffer.float, buffer.float)
            path.lineTo(buffer.float, buffer.float)
        }
        readLineStyle(buffer)
        canvas.drawPath(path, stroke)
    }

    private fun drawLine(canvas: Canvas, buffer: ByteBuffer) {
        readLineStyle(buffer)
        path.rewind()
        val points = buffer.int
        path.moveTo(buffer.float, buffer.float)
        repeat(points - 1) { path.lineTo(buffer.float, buffer.float) }
        canvas.drawPath(path, stroke)
    }

    // Premultiplied RGBA rows, the memory layout of ARGB_8888, scaled smoothly over the whole tile.
    private fun drawShade(canvas: Canvas, buffer: ByteBuffer, tileSize: Int) {
        val width = buffer.int
        val height = buffer.int
        val length = buffer.int
        val pixels = ByteBuffer.wrap(buffer.array(), buffer.position(), length)
        buffer.position(buffer.position() + length)
        val shade = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        shade.copyPixelsFromBuffer(pixels)
        shadeRect.set(0f, 0f, tileSize.toFloat(), tileSize.toFloat())
        canvas.drawBitmap(shade, null, shadeRect, shadePaint)
        shade.recycle()
    }

    private fun readLineStyle(buffer: ByteBuffer) = lineStyles.read(buffer, stroke)

    private companion object {
        const val AREA = 0
        const val LINE = 1
    }
}

/** Sets a stroke paint to a cpu_render::LineStyle written by the core: color, width, cap, join, dashes. */
internal class LineStyleReader {
    private val dashEffects = HashMap<List<Float>, DashPathEffect>()

    fun read(buffer: ByteBuffer, stroke: Paint) {
        stroke.color = buffer.int
        stroke.strokeWidth = buffer.float
        stroke.strokeCap = CAPS[buffer.get().toInt()]
        stroke.strokeJoin = JOINS[buffer.get().toInt()]
        val dashes = buffer.int
        stroke.pathEffect =
            if (dashes == 0) {
                null
            } else {
                val intervals = List(dashes) { buffer.float }
                dashEffects.getOrPut(intervals) { DashPathEffect(intervals.toFloatArray(), 0f) }
            }
    }

    private companion object {
        // cpu_render::LineCap and LineJoin order.
        val CAPS = arrayOf(Paint.Cap.BUTT, Paint.Cap.ROUND, Paint.Cap.SQUARE)
        val JOINS = arrayOf(Paint.Join.MITER, Paint.Join.ROUND, Paint.Join.BEVEL)
    }
}
