package app.organicmaps.wear.map

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF

internal data class TileKey(val x: Int, val y: Int, val zoom: Int)

/** The last rasterized tiles of the map and how they are drawn, for the render thread only. */
internal class TileCache {
    // Evicted tiles are not recycled: the recorded frame may still draw them. Their pixels go with the last
    // reference.
    private val tiles =
        object : LinkedHashMap<TileKey, Bitmap>(MAX_TILES, LOAD_FACTOR, true) {
            override fun removeEldestEntry(eldest: MutableMap.MutableEntry<TileKey, Bitmap>): Boolean = size > limit
        }
    private var limit = MAX_TILES
    private val fallbackRect = RectF()
    private val tilePaint = Paint(Paint.FILTER_BITMAP_FLAG)

    /** x, y, zoom of each. */
    fun keys(): IntArray = tiles.keys.flatMap { listOf(it.x, it.y, it.zoom) }.toIntArray()

    /** Never fewer than these, or the missing ones would be rendered over and over; they go last. */
    fun keep(keys: List<TileKey>) {
        limit = maxOf(MAX_TILES, keys.size)
        for (key in keys) tiles[key]
    }

    operator fun set(key: TileKey, bitmap: Bitmap) {
        tiles[key] = bitmap
    }

    fun clear() = tiles.clear()

    fun recycle() {
        tiles.values.forEach { it.recycle() }
        tiles.clear()
    }

    /** False when the tile is not there. */
    fun draw(canvas: Canvas, key: TileKey, rect: RectF): Boolean {
        val bitmap = tiles[key] ?: return false
        canvas.drawBitmap(bitmap, null, rect, tilePaint)
        return true
    }

    /**
     * Until a tile is rendered, the cached ones of the zooms around it, as the phone keeps the last zoom's tiles: a
     * coarser one stretched, if only one of the cover, then finer ones shrunk over it.
     */
    fun drawFallback(canvas: Canvas, key: TileKey, rect: RectF) {
        drawCoarser(canvas, key, rect)
        drawFiner(canvas, key, rect)
    }

    private fun drawFiner(canvas: Canvas, key: TileKey, rect: RectF) {
        val w = rect.width() / 2
        val h = rect.height() / 2
        for (i in 0 until FINER_TILES) {
            val bitmap = tiles[TileKey(key.x * 2 + i % 2, key.y * 2 + i / 2, key.zoom + 1)] ?: continue
            val left = rect.left + i % 2 * w
            val top = rect.top + i / 2 * h
            fallbackRect.set(left, top, left + w, top + h)
            canvas.drawBitmap(bitmap, null, fallbackRect, tilePaint)
        }
    }

    private fun drawCoarser(canvas: Canvas, key: TileKey, rect: RectF) {
        for (up in 1..key.zoom) {
            val parent = TileKey(key.x shr up, key.y shr up, key.zoom - up)
            val bitmap = tiles[parent] ?: continue
            val count = 1 shl up
            val w = rect.width()
            val h = rect.height()
            val left = rect.left - (key.x - (parent.x shl up)) * w
            val top = rect.top - (key.y - (parent.y shl up)) * h
            canvas.save()
            canvas.clipRect(rect)
            fallbackRect.set(left, top, left + w * count, top + h * count)
            canvas.drawBitmap(bitmap, null, fallbackRect, tilePaint)
            canvas.restore()
            return
        }
    }

    private companion object {
        // 512 x 512 tiles of 1 MB each, as on watchOS.
        const val MAX_TILES = 24
        const val LOAD_FACTOR = 0.75f
        const val FINER_TILES = 4
    }
}
