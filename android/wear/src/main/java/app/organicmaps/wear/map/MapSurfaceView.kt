package app.organicmaps.wear.map

import android.annotation.SuppressLint
import android.content.Context
import android.view.GestureDetector
import android.view.HapticFeedbackConstants
import android.view.InputDevice
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import kotlin.math.floor

/**
 * The map's own surface layer, drawn by [MapRenderer] from its thread. A finger drags the map, a double tap zooms
 * in, the crown or the bezel zooms in and out with a tick at every half level, as the Digital Crown does on
 * watchOS.
 */
@SuppressLint("ViewConstructor")
internal class MapSurfaceView(context: Context, private val renderer: MapRenderer) :
    SurfaceView(context),
    SurfaceHolder.Callback {
    private val gestures =
        GestureDetector(
            context,
            object : GestureDetector.SimpleOnGestureListener() {
                override fun onDown(e: MotionEvent): Boolean = true

                override fun onScroll(e1: MotionEvent?, e2: MotionEvent, distanceX: Float, distanceY: Float): Boolean {
                    val tileSize = renderer.worldTileSizePx
                    if (tileSize == 0) return false
                    renderer.setCamera(renderer.camera.dragged(-distanceX, -distanceY, tileSize))
                    return true
                }

                override fun onDoubleTap(e: MotionEvent): Boolean {
                    renderer.setCamera(renderer.camera.zoomedBy(1.0))
                    return true
                }
            },
        )

    init {
        holder.addCallback(this)
        // Rotary events go to the focused view.
        isFocusable = true
        isFocusableInTouchMode = true
    }

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(event: MotionEvent): Boolean = gestures.onTouchEvent(event)

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if (event.action != MotionEvent.ACTION_SCROLL || !event.isFromSource(InputDevice.SOURCE_ROTARY_ENCODER)) {
            return super.onGenericMotionEvent(event)
        }
        // Clockwise gives negative values and zooms in, as the crown does on the Apple Watch.
        val delta = -event.getAxisValue(MotionEvent.AXIS_SCROLL) * ZOOM_PER_ROTARY_UNIT
        val before = renderer.camera
        val after = before.zoomedBy(delta.toDouble())
        if (floor(after.zoom / TICK_ZOOM) != floor(before.zoom / TICK_ZOOM)) {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
        }
        renderer.setCamera(after)
        return true
    }

    override fun surfaceCreated(holder: SurfaceHolder) = Unit

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        renderer.setSurface(holder.surface, width, height)
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        renderer.setSurface(null, 0, 0)
    }

    private companion object {
        // Our choice: about four crown steps per zoom level.
        const val ZOOM_PER_ROTARY_UNIT = 0.25f
        const val TICK_ZOOM = 0.5
    }
}
