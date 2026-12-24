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
            override fun removeEldestEntry(eldest: MutableMap.MutableEntry<TileKey, Bitmap>): Boolean = size > MAX_TILES
        }
    private val fallbackRect = RectF()
    private val tilePaint = Paint(Paint.FILTER_BITMAP_FLAG)

    operator fun contains(key: TileKey): Boolean = tiles.containsKey(key)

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
     * coarser one stretched, then finer ones shrunk over it. Whether they cover the square.
     */
    fun drawFallback(canvas: Canvas, key: TileKey, rect: RectF): Boolean {
        val isCovered = drawCoarser(canvas, key, rect)
        return drawFiner(canvas, key, rect) || isCovered
    }

    private fun drawFiner(canvas: Canvas, key: TileKey, rect: RectF): Boolean {
        val w = rect.width() / 2
        val h = rect.height() / 2
        var count = 0
        for (i in 0 until FINER_TILES) {
            val bitmap = tiles[TileKey(key.x * 2 + i % 2, key.y * 2 + i / 2, key.zoom + 1)] ?: continue
            val left = rect.left + i % 2 * w
            val top = rect.top + i / 2 * h
            fallbackRect.set(left, top, left + w, top + h)
            canvas.drawBitmap(bitmap, null, fallbackRect, tilePaint)
            ++count
        }
        return count == FINER_TILES
    }

    private fun drawCoarser(canvas: Canvas, key: TileKey, rect: RectF): Boolean {
        for (up in 1..minOf(MAX_FALLBACK_LEVELS, key.zoom)) {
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
            return true
        }
        return false
    }

    private companion object {
        // 512 x 512 tiles of 1 MB each, as on watchOS.
        const val MAX_TILES = 24
        const val LOAD_FACTOR = 0.75f
        const val MAX_FALLBACK_LEVELS = 3
        const val FINER_TILES = 4
    }
}
