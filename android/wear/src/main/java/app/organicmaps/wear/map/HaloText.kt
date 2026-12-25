package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Typeface

/** A text over the map with a halo, as the map's labels have. Render thread only. */
internal class HaloText(private val fontPx: Float, typeface: Typeface = Typeface.DEFAULT) {
    private val text =
        Paint(FLAGS).apply {
            textAlign = Paint.Align.CENTER
            this.typeface = typeface
        }
    private val halo =
        Paint(text).apply {
            style = Paint.Style.STROKE
            strokeJoin = Paint.Join.ROUND
        }
    private val metrics = Paint.FontMetrics()

    /** By the map's setting of its texts. */
    fun setLarge(isLarge: Boolean) {
        text.textSize = fontPx * (if (isLarge) LARGE_FONT_SCALE else 1f)
        text.getFontMetrics(metrics)
        halo.textSize = text.textSize
        halo.strokeWidth = text.textSize * LabelPainter.HALO_STROKE
    }

    fun setColors(color: Int, haloColor: Int) {
        text.color = color
        halo.color = haloColor
    }

    fun width(string: String): Float = text.measureText(string)

    val height: Float get() = metrics.descent - metrics.ascent

    /** [x] and [y]: the text's middle. */
    fun draw(canvas: Canvas, string: String, x: Float, y: Float) {
        val baseline = y - (metrics.ascent + metrics.descent) / 2
        canvas.drawText(string, x, baseline, halo)
        canvas.drawText(string, x, baseline, text)
    }

    private companion object {
        const val FLAGS = Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG

        // wearable's kLargeFontScale.
        const val LARGE_FONT_SCALE = 1.6f
    }
}
