package app.organicmaps.wear.map

import android.graphics.Canvas
import android.graphics.RectF
import android.os.SystemClock
import android.os.Trace
import app.organicmaps.wear.core.WearMapNative
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.roundToInt

/**
 * The tiles of the map's frames: which to render and in what order is the core's rule (wearable/tile_plan.hpp). Render
 * thread only.
 */
internal class MapTiles(private val margin: Int) {
    /** What a round of rendering brought. */
    enum class Rendered {
        /** Tiles the screen waits for: a frame is to be composed. */
        AWAITED,

        /** Only tiles to zoom out later: nothing changes on the screen. */
        AHEAD,

        NOTHING,
    }

    /** The ground's color of the last tile. */
    var background = DEFAULT_BACKGROUND
        private set

    private val cache = TileCache()
    private val rasterizer = TileRasterizer()
    private val rect = RectF()

    // Created with the first scene: the core is loaded by then.
    private val pacer by lazy { WearMapNative.nativeTilePacerCreate() }
    private var lastScene: MapScene? = null

    fun clear() = cache.clear()

    fun recycle() = cache.recycle()

    /** The user zooms or drags the map. */
    fun follow(scene: MapScene) {
        val last = lastScene
        lastScene = scene
        if (last == null) return
        if (scene.cameraEnd.zoom != last.cameraEnd.zoom) {
            WearMapNative.nativeTilePacerOnZoom(pacer, now())
        } else if (scene.isDragging && (scene.camera.lat != last.camera.lat || scene.camera.lon != last.camera.lon)) {
            WearMapNative.nativeTilePacerOnDrag(pacer, now())
        }
    }

    /** Those missing where the map goes, if it is time for them: at least one and more for up to [maxMs]. */
    fun render(map: Long, scene: MapScene, widthPx: Int, heightPx: Int, maxMs: Long): Rendered {
        val end = scene.cameraEnd
        val plan =
            WearMapNative.nativeTilePlan(
                map,
                end.lat,
                end.lon,
                end.zoom,
                widthPx,
                heightPx,
                end.heading,
                end.centerOffsetXPx,
                end.centerOffsetYPx,
                end.tilt.degrees,
                margin,
                WearMapNative.nativeTilePacerStep(pacer, now(), scene.savesPower),
                cache.keys(),
            )
        val (awaited, count) = plan
        val keys = List((plan.size - 2) / KEY_FIELDS) { TileKey(plan[2 + it * 3], plan[3 + it * 3], plan[4 + it * 3]) }
        cache.keep(keys.drop(count))
        val start = SystemClock.uptimeMillis()
        for (key in keys.take(count)) {
            render(map, key)
            if (SystemClock.uptimeMillis() - start >= maxMs) break
        }
        return when {
            count == 0 -> Rendered.NOTHING
            awaited == 0 -> Rendered.AHEAD
            else -> Rendered.AWAITED
        }
    }

    /** Until it is time for the next ones, 0 when it does not come by itself. */
    fun millisToNext(scene: MapScene): Long =
        (WearMapNative.nativeTilePacerSecondsToNext(pacer, now(), scene.savesPower) * MS_PER_S).toLong()

    private fun render(map: Long, key: TileKey) {
        Trace.beginSection("Tile")
        val bytes = WearMapNative.nativeRenderTile(map, key.x, key.y, key.zoom)
        background = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).getInt(0)
        cache[key] = rasterizer.rasterize(bytes)
        Trace.endSection()
    }

    /** They go to their north-up square, turned by the heading around the center's point on the frame. */
    fun draw(canvas: Canvas, map: Long, camera: MapCamera, widthPx: Int, heightPx: Int) {
        val space =
            WearMapNative.nativeVisibleTiles(
                map,
                camera.lat,
                camera.lon,
                camera.zoom,
                widthPx,
                heightPx,
                camera.heading,
                camera.centerOffsetXPx,
                camera.centerOffsetYPx,
                camera.tilt.degrees,
                margin,
            )
        canvas.save()
        canvas.translate(space[0], space[1])
        canvas.rotate(-Math.toDegrees(space[2].toDouble()).toFloat())
        canvas.translate(-space[3] / 2, -space[4] / 2)
        for (i in SPACE_FIELDS until space.size step TILE_FIELDS) {
            val key = TileKey(space[i].toInt(), space[i + 1].toInt(), space[i + 2].toInt())
            // Whole pixels, so that neighbour tiles share edges without seams.
            rect.set(
                space[i + 3].roundToInt().toFloat(),
                space[i + 4].roundToInt().toFloat(),
                space[i + 5].roundToInt().toFloat(),
                space[i + 6].roundToInt().toFloat(),
            )
            if (!cache.draw(canvas, key, rect)) cache.drawFallback(canvas, key, rect)
        }
        canvas.restore()
    }

    private fun now() = SystemClock.uptimeMillis() / MS_PER_S

    private companion object {
        const val DEFAULT_BACKGROUND = 0xFFEEEEEE.toInt()
        const val MS_PER_S = 1000.0

        // nativeTilePlan: x, y, zoom.
        const val KEY_FIELDS = 3

        // nativeVisibleTiles: the tile space, then each tile.
        const val SPACE_FIELDS = 5
        const val TILE_FIELDS = 7
    }
}
