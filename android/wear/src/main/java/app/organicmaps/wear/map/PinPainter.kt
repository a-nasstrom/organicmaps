package app.organicmaps.wear.map

import android.graphics.Bitmap
import android.graphics.BlurMaskFilter
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import android.graphics.drawable.Drawable
import kotlin.math.ceil
import kotlin.math.roundToInt

/**
 * The pin a tap dropped, its foot on the point, as DroppedPin in the watchOS app's MapScreen: the phone's bookmark pin
 * in its selection red, 28 dp high, over a soft shadow. Both are drawn once into bitmaps.
 */
internal class PinPainter(drawable: Drawable, density: Float) {
    private val pin: Bitmap
    private val shadow: Bitmap
    private val shadowPad: Int
    private val shadowOffset = SHADOW_OFFSET_DP * density
    private val paint = Paint(Paint.FILTER_BITMAP_FLAG)

    // Of a letter, in place of the white dot.
    private val headRadius = HEAD_RADIUS_DP * density
    private val headY = HEAD_Y_DP * density
    private val headPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = HEAD_COLOR }
    private val letterPaint =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.WHITE
            textSize = LETTER_DP * density
            textAlign = Paint.Align.CENTER
            typeface = Typeface.DEFAULT_BOLD
        }

    init {
        val height = (HEIGHT_DP * density).roundToInt()
        val width = (height * drawable.intrinsicWidth.toFloat() / drawable.intrinsicHeight).roundToInt()
        pin = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        drawable.setBounds(0, 0, width, height)
        drawable.draw(Canvas(pin))

        val blur = SHADOW_BLUR_DP * density
        shadowPad = ceil(blur * 2).toInt()
        shadow = Bitmap.createBitmap(width + 2 * shadowPad, height + 2 * shadowPad, Bitmap.Config.ARGB_8888)
        val mask = pin.extractAlpha()
        val blurred =
            Paint(Paint.ANTI_ALIAS_FLAG).apply {
                color = SHADOW_COLOR
                maskFilter = BlurMaskFilter(blur, BlurMaskFilter.Blur.NORMAL)
            }
        Canvas(shadow).drawBitmap(mask, shadowPad.toFloat(), shadowPad.toFloat(), blurred)
        mask.recycle()
    }

    fun draw(canvas: Canvas, x: Float, y: Float, letter: String) {
        val left = x - pin.width / 2f
        val top = y - pin.height * FOOT_SHARE
        canvas.drawBitmap(shadow, left - shadowPad, top - shadowPad + shadowOffset, paint)
        canvas.drawBitmap(pin, left, top, paint)
        if (letter.isEmpty()) return
        canvas.drawCircle(x, top + headY, headRadius, headPaint)
        val middle = (letterPaint.ascent() + letterPaint.descent()) / 2
        canvas.drawText(letter, x, top + headY - middle, letterPaint)
    }

    private companion object {
        const val HEIGHT_DP = 28f
        const val HEAD_RADIUS_DP = 7.8f
        const val HEAD_Y_DP = 9.8f
        const val LETTER_DP = 12f
        const val HEAD_COLOR = 0xFFE53935.toInt()

        // The foot from the top, as a share of the height (26.9 of the pin's 30).
        const val FOOT_SHARE = 26.9f / 30

        // MapScreen.swift: black at 40 %, a 1.5 pt blur, 1 pt down.
        const val SHADOW_COLOR = 0x66000000
        const val SHADOW_BLUR_DP = 1.5f
        const val SHADOW_OFFSET_DP = 1f
    }
}
