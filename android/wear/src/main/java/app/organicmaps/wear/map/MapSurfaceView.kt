package app.organicmaps.wear.map

import android.annotation.SuppressLint
import android.content.Context
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView

/**
 * The map's own surface layer, drawn by [MapRenderer] from its thread. A finger drags the map, a double tap zooms
 * in; the crown is the map screen's (MapScreen.kt).
 */
@SuppressLint("ViewConstructor")
internal class MapSurfaceView(context: Context, private val renderer: MapRenderer, private val model: MapModel) :
    SurfaceView(context),
    SurfaceHolder.Callback {
    private val gestures =
        GestureDetector(
            context,
            object : GestureDetector.SimpleOnGestureListener() {
                override fun onDown(e: MotionEvent): Boolean = true

                override fun onScroll(e1: MotionEvent?, e2: MotionEvent, distanceX: Float, distanceY: Float): Boolean {
                    model.drag(-distanceX, -distanceY)
                    return true
                }

                override fun onDoubleTap(e: MotionEvent): Boolean {
                    model.zoomIn()
                    return true
                }
            },
        )

    init {
        holder.addCallback(this)
    }

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(event: MotionEvent): Boolean {
        val handled = gestures.onTouchEvent(event)
        if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL) {
            model.endDrag()
        }
        return handled
    }

    override fun surfaceCreated(holder: SurfaceHolder) = Unit

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        renderer.setSurface(holder.surface, width, height)
        model.setScreenSize(width, height)
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        renderer.setSurface(null, 0, 0)
    }
}
