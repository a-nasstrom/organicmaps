package app.organicmaps.wear

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.drawable.GradientDrawable
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

/**
 * The app's note before the system asks for an access, as the watchOS app's AccessNote: what it is for and what comes
 * next, then Continue and Later. Without the access the app goes on without what it gives.
 */
@SuppressLint("ViewConstructor")
internal class AccessNote(context: Context, title: Int, text: Int, private val answer: (Boolean) -> Unit) :
    ScrollView(context) {
    private val density = resources.displayMetrics.density

    init {
        setBackgroundColor(Color.BLACK)
        isFillViewport = true
        // Round screens: the content stays inside a 192 dp circle (Wear app quality, WO-V16).
        val padding = (resources.displayMetrics.widthPixels * SIDE_PADDING_SHARE).toInt()
        val column =
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                gravity = Gravity.CENTER_HORIZONTAL
                setPadding(padding, padding, padding, padding)
            }
        column.addView(LocationIcon(context), LinearLayout.LayoutParams(dp(ICON_DP), dp(ICON_DP)))
        column.addView(label(title, TITLE_SP, Color.WHITE))
        column.addView(label(text, TEXT_SP, SECONDARY_TEXT))
        column.addView(button(R.string.continue_button, CONTINUE_TINT) { answer(true) })
        column.addView(button(R.string.later, LATER_TINT) { answer(false) })
        addView(column)
    }

    private fun label(text: Int, sizeSp: Float, color: Int) = TextView(context).apply {
        setText(text)
        setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp)
        setTextColor(color)
        gravity = Gravity.CENTER
        setPadding(0, dp(GAP_DP), 0, 0)
    }

    private fun button(text: Int, tint: Int, onClick: () -> Unit) = TextView(context).apply {
        setText(text)
        setTextSize(TypedValue.COMPLEX_UNIT_SP, TEXT_SP)
        setTextColor(Color.WHITE)
        gravity = Gravity.CENTER
        maxLines = 1
        // At least 48 dp to touch (Wear app quality, WO-V2).
        minHeight = dp(BUTTON_HEIGHT_DP)
        background = GradientDrawable().apply {
            cornerRadius = dp(BUTTON_HEIGHT_DP) / 2f
            setColor(tint)
        }
        setOnClickListener { onClick() }
        layoutParams =
            LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT)
                .apply { topMargin = dp(GAP_DP) }
    }

    private fun dp(value: Float) = (value * density).toInt()

    /** The location arrow in blue, as the note's image on watchOS. */
    private class LocationIcon(context: Context) : View(context) {
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = ICON_COLOR }
        private val path = Path()

        override fun onDraw(canvas: Canvas) {
            val size = minOf(width, height) / 2f
            val cx = width / 2f
            val cy = height / 2f
            path.rewind()
            path.moveTo(cx + size, cy - size)
            path.lineTo(cx - size, cy - size * 0.1f)
            path.lineTo(cx - size * 0.05f, cy + size * 0.05f)
            path.lineTo(cx + size * 0.1f, cy + size)
            path.close()
            canvas.drawPath(path, paint)
        }
    }

    private companion object {
        const val SIDE_PADDING_SHARE = 0.12f
        const val ICON_DP = 22f
        const val GAP_DP = 8f
        const val BUTTON_HEIGHT_DP = 48f
        const val TITLE_SP = 16f
        const val TEXT_SP = 13f
        const val SECONDARY_TEXT = 0xFFAAAAAA.toInt()
        const val CONTINUE_TINT = 0xFF2E7D32.toInt()
        const val LATER_TINT = 0xFF303030.toInt()
        const val ICON_COLOR = 0xFF1E96F0.toInt()
    }
}
