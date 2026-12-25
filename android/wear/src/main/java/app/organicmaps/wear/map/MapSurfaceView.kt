package app.organicmaps.wear.map

import android.annotation.SuppressLint
import android.content.Context
import android.view.GestureDetector
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.ViewConfiguration
import kotlin.math.hypot

/** What the fingers do on the map besides dragging it: points in pixels of the map. */
internal interface MapTouches {
    /** A tap or a long tap may open a card: not on an outing. */
    val mayOpenCard: Boolean

    /** A tap drops a pin. */
    fun onTap(x: Float, y: Float)

    /** The ring of a long tap shows there, or goes. */
    fun onLongPressRing(x: Float, y: Float, shown: Boolean)

    /** The long tap's ring is full: it selects the nearest object. */
    fun onLongPress(x: Float, y: Float)

    /** A double tap toggles two zooms. */
    fun onDoubleTap(x: Float, y: Float)

    /** What a long tap selected goes on being chosen as the finger moves. */
    val isLongTapped: Boolean

    /** The finger moved the map from it. */
    fun onDragFromLongTapped()
}

/**
 * The map's own surface layer, drawn by [MapRenderer] from its thread. A finger drags the map, a double tap toggles
 * two zooms, a tap and a long tap select as on watchOS (MapScreen.swift, LongPress): the long tap shows a ring filling
 * around the finger and runs once it is full; moving the finger makes it a drag. The crown is the map screen's
 * (MapScreen.kt).
 */
@SuppressLint("ViewConstructor")
internal class MapSurfaceView(
    context: Context,
    private val renderer: MapRenderer,
    private val model: MapModel,
    private val touches: MapTouches,
) : SurfaceView(context),
    SurfaceHolder.Callback {
    private val slop = ViewConfiguration.get(context).scaledTouchSlop
    private val slopAfterPress = SLOP_AFTER_PRESS_DP * context.resources.displayMetrics.density
    private var pressX = 0f
    private var pressY = 0f
    private var isPressing = false

    /** No other screen is over the map. */
    var isOnTop = true

    // The long tap ran: the finger's release is not a tap.
    private var hasFired = false

    private val showRing = Runnable { touches.onLongPressRing(pressX, pressY, shown = true) }
    private val fire =
        Runnable {
            performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
            hasFired = true
            isPressing = false
            touches.onLongPressRing(pressX, pressY, shown = false)
            touches.onLongPress(pressX, pressY)
        }

    private val gestures =
        GestureDetector(
            context,
            object : GestureDetector.SimpleOnGestureListener() {
                override fun onDown(e: MotionEvent): Boolean = true

                override fun onScroll(e1: MotionEvent?, e2: MotionEvent, distanceX: Float, distanceY: Float): Boolean {
                    if (touches.isLongTapped) {
                        // Not by the tremble of the finger still down after the long tap.
                        if (hasFired && hypot(e2.x - pressX, e2.y - pressY) <= slopAfterPress) return true
                        touches.onDragFromLongTapped()
                    }
                    // Nor does it take the map from what it selected.
                    if (hasFired && !model.picking.isActive) return true
                    model.drag(e2.x + distanceX, e2.y + distanceY, e2.x, e2.y)
                    return true
                }

                override fun onSingleTapConfirmed(e: MotionEvent): Boolean {
                    if (!hasFired) touches.onTap(e.x, e.y)
                    return true
                }

                override fun onDoubleTap(e: MotionEvent): Boolean {
                    touches.onDoubleTap(e.x, e.y)
                    return true
                }
            },
        ).apply { setIsLongpressEnabled(false) }

    init {
        holder.addCallback(this)
    }

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(event: MotionEvent): Boolean {
        trackLongPress(event)
        val handled = gestures.onTouchEvent(event)
        if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL) {
            model.endDrag()
        }
        return handled
    }

    private fun trackLongPress(event: MotionEvent) {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                pressX = event.x
                pressY = event.y
                hasFired = false
                // The mark chooses while it is there. On an outing a hold selects nothing: no ring either.
                if (model.picking.isActive || !touches.mayOpenCard) return
                isPressing = true
                postDelayed(showRing, RING_DELAY_MS)
                postDelayed(fire, LONG_PRESS_MS)
            }

            MotionEvent.ACTION_MOVE ->
                if (isPressing && hypot(event.x - pressX, event.y - pressY) > slop) stopLongPress()

            // Lifted before the ring is full, it is a tap.
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL, MotionEvent.ACTION_POINTER_DOWN -> stopLongPress()
        }
    }

    private fun stopLongPress() {
        if (!isPressing) return
        isPressing = false
        removeCallbacks(showRing)
        removeCallbacks(fire)
        touches.onLongPressRing(pressX, pressY, shown = false)
    }

    // The window takes a finger moving right for the swipe back, unless what is under it scrolls: the map does.
    override fun canScrollHorizontally(direction: Int): Boolean = isOnTop

    override fun surfaceCreated(holder: SurfaceHolder) = Unit

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        renderer.setSurface(holder.surface, width, height)
        model.setScreenSize(width, height)
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        stopLongPress()
        renderer.setSurface(null, 0, 0)
    }

    companion object {
        // MapScreen.swift, LongPress: a second; the ring shows after 0.15 s, so that a tap does not flash it.
        const val LONG_PRESS_MS = 1000L
        const val RING_DELAY_MS = 150L

        // As on watchOS.
        const val SLOP_AFTER_PRESS_DP = 24f
    }
}
