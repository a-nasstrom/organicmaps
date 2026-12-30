package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Matrix
import android.graphics.Paint
import android.graphics.Path
import android.graphics.PointF
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

/**
 * Draws what the user put on the map for a frame (WriteUserFrame in WearMap.cpp) over its tiles, as DrawUserFrame in
 * WatchCanvas.mm: the areas and the lines; the marks stand upright over the frame, each at its place there. Render
 * thread only.
 */
internal class UserPainter {
    @Suppress("LongParameterList")
    private class Mark(
        val center: PointF,
        val radius: Float,
        val outline: Float,
        val color: Int,
        val outlineColor: Int,
        /** wearable::MarkShape. */
        val shape: Int,
        val letter: String,
        val letterSize: Float,
    )

    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val stroke = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val shadow = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val text =
        Paint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG).apply { textAlign = Paint.Align.CENTER }
    private val metrics = Paint.FontMetrics()
    private val path = Path()
    private val lineStyles = LineStyleReader()
    private var marks = emptyList<Mark>()
    private val point = FloatArray(2)

    fun draw(canvas: Canvas, bytes: ByteArray) {
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        repeat(buffer.int) { drawArea(canvas, buffer) }
        repeat(buffer.int) { drawLine(canvas, buffer) }
        marks = List(buffer.int) { readMark(buffer) }
    }

    /** The last frame's, where the frame is now. */
    fun drawMarks(canvas: Canvas, frameToScreen: Matrix) {
        for (mark in marks) {
            point[0] = mark.center.x
            point[1] = mark.center.y
            frameToScreen.mapPoints(point)
            drawMark(canvas, mark, point[0], point[1])
        }
    }

    // Its rings even-odd, so that holes stay empty; outlined only when the outline has a width.
    private fun drawArea(canvas: Canvas, buffer: ByteBuffer) {
        path.rewind()
        path.fillType = Path.FillType.EVEN_ODD
        repeat(buffer.int) { readPolyline(buffer, close = true) }
        fill.color = buffer.int
        canvas.drawPath(path, fill)
        lineStyles.read(buffer, stroke)
        if (stroke.strokeWidth > 0) canvas.drawPath(path, stroke)
    }

    private fun drawLine(canvas: Canvas, buffer: ByteBuffer) {
        lineStyles.read(buffer, stroke)
        path.rewind()
        path.fillType = Path.FillType.WINDING
        readPolyline(buffer, close = false)
        canvas.drawPath(path, stroke)
    }

    private fun readPolyline(buffer: ByteBuffer, close: Boolean) {
        val count = buffer.int
        if (count == 0) return
        path.moveTo(buffer.float, buffer.float)
        repeat(count - 1) { path.lineTo(buffer.float, buffer.float) }
        if (close) path.close()
    }

    // Center, radius, outline width, color, outline color, shape (wearable::MarkShape), letter, its size.
    private fun readMark(buffer: ByteBuffer) = Mark(
        center = PointF(buffer.float, buffer.float),
        radius = buffer.float,
        outline = buffer.float,
        color = buffer.int,
        outlineColor = buffer.int,
        shape = buffer.get().toInt(),
        letter = ByteArray(buffer.int).also(buffer::get).toString(Charsets.UTF_8),
        letterSize = buffer.float,
    )

    private fun drawMark(canvas: Canvas, mark: Mark, x: Float, y: Float) {
        val radius = mark.radius
        val outline = mark.outline
        when (mark.shape) {
            HALO -> {
                fill.color = mark.color
                canvas.drawCircle(x, y, radius, fill)
                stroke.color = mark.outlineColor
                stroke.strokeWidth = outline
                stroke.pathEffect = null
                canvas.drawCircle(x, y, radius - outline / 2, stroke)
            }

            else -> {
                // As Google's places: a disc in the color with a white rim over a soft shadow, a white sign inside.
                shadow.color = mark.outlineColor
                shadow.setShadowLayer(outline, 0f, SHADOW_OFFSET * outline, SHADOW_COLOR)
                canvas.drawCircle(x, y, radius + outline, shadow)
                fill.color = mark.color
                canvas.drawCircle(x, y, radius, fill)
                fill.color = mark.outlineColor
                if (mark.shape == HEART) {
                    addHeart(x, y - HEART_LIFT * radius, HEART_SHARE * radius)
                    canvas.drawPath(path, fill)
                } else if (mark.shape != PLAIN) {
                    canvas.drawCircle(x, y, DOT_SHARE * radius, fill)
                }
                if (mark.letter.isNotEmpty()) {
                    text.color = mark.outlineColor
                    text.textSize = mark.letterSize
                    text.getFontMetrics(metrics)
                    canvas.drawText(mark.letter, x, y - (metrics.ascent + metrics.descent) / 2, text)
                }
            }
        }
    }

    // The heart of WatchCanvas.mm's AddHeart: its tip at the bottom, two round lobes on top.
    private fun addHeart(cx: Float, cy: Float, r: Float) {
        val lobe = r / 2
        val lobeY = cy - r * HEART_LOBE_Y
        path.rewind()
        path.fillType = Path.FillType.WINDING
        path.moveTo(cx, cy + r * HEART_TIP)
        path.cubicTo(cx - r * HEART_CURVE_X, cy + r * HEART_CURVE_Y1, cx - r, cy + r * HEART_CURVE_Y2, cx - r, lobeY)
        for (lobeX in floatArrayOf(cx - lobe, cx + lobe)) {
            for (i in 1..HEART_STEPS) {
                val angle = PI + PI * i / HEART_STEPS
                path.lineTo(lobeX + lobe * cos(angle).toFloat(), lobeY + lobe * sin(angle).toFloat())
            }
        }
        path.cubicTo(
            cx + r,
            cy + r * HEART_CURVE_Y2,
            cx + r * HEART_CURVE_X,
            cy + r * HEART_CURVE_Y1,
            cx,
            cy + r * HEART_TIP,
        )
        path.close()
    }

    private companion object {
        // wearable::MarkShape.
        const val HEART = 1
        const val HALO = 2
        const val PLAIN = 4

        // WatchCanvas.mm: the shadow 45 % black, its blur twice the rim and 0.8 rim down; the sign's sizes.
        const val SHADOW_COLOR = 0x73000000
        const val SHADOW_OFFSET = 0.8f
        const val DOT_SHARE = 0.32f
        const val HEART_SHARE = 0.56f
        const val HEART_LIFT = 0.03f
        const val HEART_TIP = 0.9f
        const val HEART_LOBE_Y = 0.2f
        const val HEART_CURVE_X = 0.15f
        const val HEART_CURVE_Y1 = 0.55f
        const val HEART_CURVE_Y2 = 0.25f
        const val HEART_STEPS = 10
    }
}
