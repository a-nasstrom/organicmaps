package app.organicmaps.wear.map

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Matrix
import android.graphics.Paint
import android.graphics.PointF
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.drawable.Drawable
import app.organicmaps.wear.core.WearMapNative
import java.nio.ByteBuffer

/**
 * The layer of labels over the map's frame, as the core placed them for it (PlaceOverlays in WearMap.cpp). The frame is
 * moved, turned and scaled to the camera between its compositions; a label only goes to its place there, upright and in
 * its size, but a text along a line turns with the line. Render thread only.
 */
internal class LabelPainter(private val mark: Drawable) {
    private class Icon(val src: Rect, val center: PointF, val width: Float, val height: Float)

    private class TextStyle(val fontSize: Float, val color: Int, val haloColor: Int)

    private class Label(
        val text: String,
        val style: TextStyle,
        val center: PointF,
        val degrees: Float,
        // Of a name along a bend, in its own axes; none of a straight text.
        val letters: List<Letter>,
    )

    private class Letter(val text: String, val x: Float, val y: Float, val degrees: Float)

    private class Capsule(
        val label: Label,
        val width: Float,
        val height: Float,
        val fill: Int,
        // Of a line inside its edge, transparent for none.
        val edge: Int,
        val edgeWidth: Float,
    )

    /** Of a mark of the outing, or a dot with a plain center; the places' are among the icons. */
    private class Badge(
        val isDot: Boolean,
        val center: PointF,
        val radius: Float,
        val symbolSize: Float,
        val fill: Int,
        val color: Int,
    )

    private var icons = emptyList<Icon>()
    private var texts = emptyList<Label>()
    private var capsules = emptyList<Capsule>()
    private var badges = emptyList<Badge>()
    private var wayName: Capsule? = null

    // Of the frame being drawn.
    private var wayNamePlace: RectF? = null
    private var isWayNameMoved = false

    private val text =
        Paint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG).apply { textAlign = Paint.Align.CENTER }
    private val halo =
        Paint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG).apply {
            textAlign = Paint.Align.CENTER
            style = Paint.Style.STROKE
            strokeJoin = Paint.Join.ROUND
        }
    private val icon = Paint(Paint.FILTER_BITMAP_FLAG)
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val edge = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val dst = RectF()
    private val metrics = Paint.FontMetrics()
    private val point = FloatArray(2)

    val measurer =
        WearMapNative.TextMeasurer { label, fontSize ->
            text.textSize = fontSize
            text.getFontMetrics(metrics)
            val width = text.measureText(label)
            val height = metrics.descent - metrics.ascent
            (width.toRawBits().toLong() shl 32) or (height.toRawBits().toLong() and 0xFFFFFFFFL)
        }

    /** The labels of a new frame, in its pixels. */
    fun read(buffer: ByteBuffer) {
        icons = List(buffer.int) { readIcon(buffer) }
        texts = List(buffer.int) { readLabel(buffer) }
        capsules = List(buffer.int) { readCapsule(buffer) }
        badges = List(buffer.int) { readBadge(buffer) }
        wayName = if (buffer.get().toInt() != 0) readCapsule(buffer) else null
    }

    /**
     * `turn` is how the frame is turned on the screen, degrees clockwise; a capsule that is not whole at its place now
     * by [isWhole] is hidden.
     */
    fun draw(canvas: Canvas, frameToScreen: Matrix, turn: Float, symbols: Bitmap?, isWhole: (RectF) -> Boolean) {
        for (item in icons) {
            if (symbols == null || item.src.isEmpty) continue
            place(frameToScreen, item.center)
            setCentered(point[0], point[1], item.width, item.height)
            canvas.drawBitmap(symbols, item.src, dst, icon)
        }
        for (item in texts) {
            place(frameToScreen, item.center)
            // Only a text along a line lies on the map; the others stand.
            drawLabel(canvas, item, point[0], point[1], if (item.degrees != 0f) item.degrees + turn else 0f)
        }
        for (item in badges) {
            place(frameToScreen, item.center)
            drawBadge(canvas, item, point[0], point[1])
        }
        for (item in capsules) {
            place(frameToScreen, item.label.center)
            setCentered(point[0], point[1], item.width, item.height)
            if (isWhole(dst)) drawCapsule(canvas, item, point[0], point[1])
        }
    }

    /** The name of the way being followed, where [placeWayName] put it. */
    fun drawWayName(canvas: Canvas) {
        val frame = wayNamePlace ?: return
        wayName?.let { drawCapsule(canvas, it, frame.centerX(), frame.centerY()) }
    }

    /**
     * The name of the way being followed gives way to [taken]: to the other side of the [position], where it
     * [isWhole], or it is not shown. It comes back once its own place is free with room to spare, not to jump there and
     * back.
     */
    fun placeWayName(position: FloatArray?, taken: List<RectF>, isWhole: (RectF) -> Boolean): RectF? {
        val own = wayNameFrame(position)
        val spare = if (isWayNameMoved && own != null) own.height() / 2 else 0f
        isWayNameMoved = own != null && taken.any { it.meets(own, spare) }
        wayNamePlace = if (isWayNameMoved) {
            wayNameFrame(position, isOtherSide = true)?.takeIf { other ->
                isWhole(other) && taken.none { it.meets(other, 0f) }
            }
        } else {
            own
        }
        return wayNamePlace
    }

    private fun RectF.meets(other: RectF, spare: Float) = left < other.right + spare && other.left < right + spare &&
        top < other.bottom + spare && other.top < bottom + spare

    private fun place(frameToScreen: Matrix, center: PointF) {
        point[0] = center.x
        point[1] = center.y
        frameToScreen.mapPoints(point)
    }

    private fun setCentered(x: Float, y: Float, width: Float, height: Float) {
        dst.set(x - width / 2, y - height / 2, x + width / 2, y + height / 2)
    }

    private fun drawLabel(canvas: Canvas, label: Label, x: Float, y: Float, degrees: Float) {
        text.textSize = label.style.fontSize
        text.color = label.style.color
        text.getFontMetrics(metrics)
        // The core places the label's center; the baseline goes half the glyphs' height below it.
        val baseline = -(metrics.ascent + metrics.descent) / 2
        canvas.save()
        canvas.translate(x, y)
        if (degrees != 0f) canvas.rotate(degrees)
        if (label.style.haloColor ushr 24 != 0) {
            halo.textSize = label.style.fontSize
            halo.color = label.style.haloColor
            halo.strokeWidth = label.style.fontSize * HALO_STROKE
            drawText(canvas, label, baseline, halo)
        }
        drawText(canvas, label, baseline, text)
        canvas.restore()
    }

    private fun drawText(canvas: Canvas, label: Label, baseline: Float, paint: Paint) {
        if (label.letters.isEmpty()) canvas.drawText(label.text, 0f, baseline, paint)
        for (letter in label.letters) {
            canvas.save()
            canvas.translate(letter.x, letter.y)
            canvas.rotate(letter.degrees)
            canvas.drawText(letter.text, 0f, baseline, paint)
            canvas.restore()
        }
    }

    private fun drawCapsule(canvas: Canvas, capsule: Capsule, x: Float, y: Float) {
        fill.color = capsule.fill
        setCentered(x, y, capsule.width, capsule.height)
        canvas.drawRoundRect(dst, capsule.height / 2, capsule.height / 2, fill)
        if (capsule.edge != 0) {
            edge.color = capsule.edge
            edge.strokeWidth = capsule.edgeWidth
            dst.inset(capsule.edgeWidth / 2, capsule.edgeWidth / 2)
            canvas.drawRoundRect(dst, dst.height() / 2, dst.height() / 2, edge)
        }
        drawLabel(canvas, capsule.label, x, y, 0f)
    }

    private fun drawBadge(canvas: Canvas, badge: Badge, x: Float, y: Float) {
        fill.color = badge.fill
        canvas.drawCircle(x, y, badge.radius, fill)
        if (badge.isDot) {
            fill.color = badge.color
            canvas.drawCircle(x, y, badge.symbolSize / 2, fill)
            return
        }
        val half = (badge.symbolSize / 2).toInt()
        mark.setTint(badge.color)
        mark.setBounds(-half, -half, half, half)
        canvas.save()
        canvas.translate(x, y)
        mark.draw(canvas)
        canvas.restore()
    }

    // The arguments are read in their order (WearMap::PlaceOverlays).
    private fun readIcon(buffer: ByteBuffer): Icon {
        val src = Rect(buffer.float.toInt(), buffer.float.toInt(), buffer.float.toInt(), buffer.float.toInt())
        val rect = RectF(buffer.float, buffer.float, buffer.float, buffer.float)
        return Icon(src, PointF(rect.centerX(), rect.centerY()), rect.width(), rect.height())
    }

    private fun readLabel(buffer: ByteBuffer) = Label(
        text = readText(buffer),
        style = TextStyle(buffer.float, buffer.int, buffer.int),
        center = PointF(buffer.float, buffer.float),
        degrees = readDegrees(buffer),
        letters = List(buffer.int) { Letter(readText(buffer), buffer.float, buffer.float, readDegrees(buffer)) },
    )

    private fun readText(buffer: ByteBuffer) = ByteArray(buffer.int).also(buffer::get).toString(Charsets.UTF_8)

    private fun readDegrees(buffer: ByteBuffer) = Math.toDegrees(buffer.float.toDouble()).toFloat()

    private fun readCapsule(buffer: ByteBuffer) = Capsule(
        label = readLabel(buffer),
        width = buffer.float,
        height = buffer.float,
        fill = buffer.int,
        edge = buffer.int,
        edgeWidth = buffer.float,
    )

    private fun readBadge(buffer: ByteBuffer) = Badge(
        isDot = buffer.get().toInt() != 0,
        center = PointF(buffer.float, buffer.float),
        radius = buffer.float,
        symbolSize = buffer.float,
        fill = buffer.int,
        color = buffer.int,
    )

    /** The core's place for the name by the position, in screen pixels; null without one. */
    fun wayNameFrame(position: FloatArray?, isOtherSide: Boolean = false): RectF? {
        val name = wayName ?: return null
        if (position == null) return null
        val down = if (isOtherSide) -name.label.center.y else name.label.center.y
        setCentered(position[0] + name.label.center.x, position[1] + down, name.width, name.height)
        return RectF(dst)
    }

    companion object {
        // The halo's stroke as a share of the font size, centered on the glyph outline (WatchCanvas.mm).
        const val HALO_STROKE = 0.24f
    }
}
