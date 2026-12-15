package app.organicmaps.wear.map

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.RectF
import android.os.Handler
import android.os.HandlerThread
import android.os.SystemClock
import android.os.Trace
import android.util.Log
import android.view.Choreographer
import android.view.Surface
import app.organicmaps.wear.core.WearMapNative
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.CountDownLatch
import kotlin.math.roundToInt

/**
 * Draws the map on a surface from its own thread, as MapModel and MWMWatchMap do on watchOS: the core gives tiles
 * and the labels of a frame, tiles are rasterized once and cached, and a frame is composed on the hardware canvas
 * only when something changed. Public methods may be called from the UI thread.
 */
internal class MapRenderer(private val visualScale: Float, private val language: String) {
    /** Paths end with a slash. */
    data class Paths(val apk: String, val writable: String, val tmp: String, val maps: String)

    private val thread = HandlerThread("MapRender").apply { start() }
    private val handler = Handler(thread.looper)

    // Owned by the render thread.
    private var map = 0L
    private var tileSizePx = 0
    private var surface: Surface? = null
    private var widthPx = 0
    private var heightPx = 0
    private var frameScheduled = false
    private var symbols: Bitmap? = null
    private var background = DEFAULT_BACKGROUND
    private val rasterizer = TileRasterizer()
    private val labels = LabelPainter()

    // Missing tiles of the last frame and their distances to the middle of the tile space.
    private val pendingTiles = ArrayList<Pair<TileKey, Float>>()
    private val tileRect = RectF()
    private val fallbackRect = RectF()
    private val tilePaint = Paint(Paint.FILTER_BITMAP_FLAG)
    private val tiles =
        object : LinkedHashMap<TileKey, Bitmap>(MAX_TILES, 0.75f, true) {
            override fun removeEldestEntry(eldest: MutableMap.MutableEntry<TileKey, Bitmap>): Boolean {
                if (size <= MAX_TILES) return false
                eldest.value.recycle()
                return true
            }
        }

    @Volatile
    var camera = MapCamera(0.0, 0.0, MapCamera.MIN_ZOOM)
        private set

    /** The core's tile at zoom 0 for the whole world, once the core is ready; 0 before. */
    @Volatile
    var worldTileSizePx = 0
        private set

    private val frameCallback = Choreographer.FrameCallback { drawFrame() }
    private val labelsAgain = Runnable { requestFrame() }

    /** Starts the core and registers the maps; `onReady` gets the camera that shows them, on the render thread. */
    fun start(paths: Paths, onReady: (MapCamera?) -> Unit) {
        handler.post {
            WearMapNative.nativeInitPlatform(paths.apk, paths.writable, paths.tmp, language)
            map = WearMapNative.nativeCreate(visualScale, language)
            tileSizePx = WearMapNative.nativeTileSizePx(map)
            val png = WearMapNative.nativeSymbolsPng(map)
            symbols = BitmapFactory.decodeByteArray(png, 0, png.size)
            WearMapNative.nativeRegisterMaps(map, paths.maps)
            worldTileSizePx = tileSizePx
            val bounds = WearMapNative.nativeCountryMapsBounds(map)
            onReady(
                if (bounds.size == 4) {
                    MapCamera((bounds[0] + bounds[2]) / 2, (bounds[1] + bounds[3]) / 2, DEFAULT_ZOOM)
                } else {
                    null
                },
            )
            drawFrame()
        }
    }

    fun setCamera(newCamera: MapCamera) {
        camera = newCamera
        requestFrame()
    }

    fun setSurface(newSurface: Surface?, width: Int, height: Int) {
        // The surface is gone after the caller returns: wait until the render thread stops drawing on it.
        val done = CountDownLatch(1)
        handler.post {
            surface = newSurface
            widthPx = width
            heightPx = height
            if (newSurface != null) drawFrame()
            done.countDown()
        }
        done.await()
    }

    /** Frees the cached tiles when the screen is hidden; the visible ones are rendered again when it comes back. */
    fun trimMemory() {
        handler.post {
            tiles.values.forEach { it.recycle() }
            tiles.clear()
        }
    }

    fun release() {
        handler.post {
            Choreographer.getInstance().removeFrameCallback(frameCallback)
            if (map != 0L) WearMapNative.nativeDestroy(map)
            map = 0L
            tiles.values.forEach { it.recycle() }
            tiles.clear()
            thread.quitSafely()
        }
    }

    // Changes until the next vsync go into one frame; nothing is drawn while nothing changes.
    private fun requestFrame() {
        handler.post {
            if (!frameScheduled && surface != null && map != 0L) {
                frameScheduled = true
                Choreographer.getInstance().postFrameCallback(frameCallback)
            }
        }
    }

    private fun drawFrame() {
        frameScheduled = false
        val target = surface ?: return
        if (map == 0L || widthPx == 0 || heightPx == 0) return
        val cam = camera
        val canvas =
            try {
                target.lockHardwareCanvas()
            } catch (e: IllegalStateException) {
                Log.w(TAG, "Cannot draw the map", e)
                return
            }
        var movedLabels = false
        // Sections for Perfetto, as the watchOS app's signposts: what a frame, its labels and a tile cost.
        Trace.beginSection("Frame")
        try {
            canvas.drawColor(background)
            drawTiles(canvas, cam)
            Trace.beginSection("Labels")
            movedLabels = drawLabels(canvas, cam)
            Trace.endSection()
        } finally {
            target.unlockCanvasAndPost(canvas)
            Trace.endSection()
        }

        handler.removeCallbacks(labelsAgain)
        if (pendingTiles.isNotEmpty()) {
            renderPendingTiles()
            requestFrame()
        } else if (movedLabels) {
            handler.postDelayed(labelsAgain, LABELS_DELAY_MS)
        }
    }

    // Tiles go to their north-up square, turned by the heading around the center's point on the screen.
    private fun drawTiles(canvas: Canvas, cam: MapCamera) {
        val space =
            WearMapNative.nativeVisibleTiles(map, cam.lat, cam.lon, cam.zoom, widthPx, heightPx, HEADING)
        canvas.save()
        canvas.translate(space[0], space[1])
        canvas.rotate(-Math.toDegrees(space[2].toDouble()).toFloat())
        canvas.translate(-space[3] / 2, -space[4] / 2)
        pendingTiles.clear()
        val cx = space[3] / 2
        val cy = space[4] / 2
        var i = SPACE_FIELDS
        while (i < space.size) {
            val key = TileKey(space[i].toInt(), space[i + 1].toInt(), space[i + 2].toInt())
            // Whole pixels, so that neighbour tiles share edges without seams.
            tileRect.set(
                space[i + 3].roundToInt().toFloat(),
                space[i + 4].roundToInt().toFloat(),
                space[i + 5].roundToInt().toFloat(),
                space[i + 6].roundToInt().toFloat(),
            )
            val bitmap = tiles[key]
            if (bitmap != null) {
                canvas.drawBitmap(bitmap, null, tileRect, tilePaint)
            } else {
                val dx = tileRect.centerX() - cx
                val dy = tileRect.centerY() - cy
                pendingTiles.add(key to dx * dx + dy * dy)
                drawFallback(canvas, key, tileRect)
            }
            i += TILE_FIELDS
        }
        canvas.restore()
        pendingTiles.sortBy { it.second }
    }

    // Until a tile is rendered, a coarser cached one stretched over it, as the phone keeps the last zoom's tiles.
    private fun drawFallback(canvas: Canvas, key: TileKey, rect: RectF) {
        for (up in 1..MAX_FALLBACK_LEVELS) {
            if (key.zoom - up < 0) return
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

    private fun drawLabels(canvas: Canvas, cam: MapCamera): Boolean {
        val bytes =
            WearMapNative.nativePlaceOverlays(
                map,
                cam.lat,
                cam.lon,
                cam.zoom,
                widthPx,
                heightPx,
                HEADING,
                labels.measurer,
            )
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val moved = buffer.get().toInt() != 0
        labels.draw(canvas, buffer, symbols)
        return moved
    }

    // The nearest first, for up to a batch's time: a frame after each batch, not after each tile.
    private fun renderPendingTiles() {
        val start = SystemClock.uptimeMillis()
        val missing = pendingTiles.map { it.first }.filterNot { tiles.containsKey(it) }
        for (key in missing) {
            Trace.beginSection("Tile")
            val bytes = WearMapNative.nativeRenderTile(map, key.x, key.y, key.zoom)
            background = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).getInt(0)
            tiles[key] = rasterizer.rasterize(bytes)
            Trace.endSection()
            if (SystemClock.uptimeMillis() - start > TILES_BATCH_MS) break
        }
    }

    data class TileKey(val x: Int, val y: Int, val zoom: Int)

    private companion object {
        const val TAG = "MapRenderer"
        const val DEFAULT_ZOOM = 15.0
        const val HEADING = 0.0

        // 512 x 512 tiles of 1 MB each, as on watchOS.
        const val MAX_TILES = 24
        const val MAX_FALLBACK_LEVELS = 3
        const val TILES_BATCH_MS = 100L

        // After the map stops, its labels are placed for it (MapModel.swift, labelsDelay).
        const val LABELS_DELAY_MS = 200L
        const val DEFAULT_BACKGROUND = 0xFFEEEEEE.toInt()

        // nativeVisibleTiles: the tile space, then each tile.
        const val SPACE_FIELDS = 5
        const val TILE_FIELDS = 7
    }
}

/** Draws the icons and labels the core placed for a frame (PlaceOverlays in WearMap.cpp). Render thread only. */
internal class LabelPainter {
    private val text =
        Paint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG).apply { textAlign = Paint.Align.CENTER }
    private val halo =
        Paint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG).apply {
            textAlign = Paint.Align.CENTER
            style = Paint.Style.STROKE
            strokeJoin = Paint.Join.ROUND
        }
    private val icon = Paint(Paint.FILTER_BITMAP_FLAG)
    private val src = Rect()
    private val dst = RectF()
    private val metrics = Paint.FontMetrics()

    val measurer =
        WearMapNative.TextMeasurer { label, fontSize ->
            text.textSize = fontSize
            text.getFontMetrics(metrics)
            val width = text.measureText(label)
            val height = metrics.descent - metrics.ascent
            (width.toRawBits().toLong() shl 32) or (height.toRawBits().toLong() and 0xFFFFFFFFL)
        }

    fun draw(canvas: Canvas, buffer: ByteBuffer, symbols: Bitmap?) {
        repeat(buffer.int) {
            src.set(buffer.float.toInt(), buffer.float.toInt(), buffer.float.toInt(), buffer.float.toInt())
            dst.set(buffer.float, buffer.float, buffer.float, buffer.float)
            if (symbols != null && !src.isEmpty) canvas.drawBitmap(symbols, src, dst, icon)
        }
        repeat(buffer.int) { drawLabel(canvas, buffer) }
    }

    // A label: text, font size, color, halo color, center, angle.
    private fun drawLabel(canvas: Canvas, buffer: ByteBuffer) {
        val bytes = ByteArray(buffer.int)
        buffer.get(bytes)
        val label = String(bytes, Charsets.UTF_8)
        val fontSize = buffer.float
        text.textSize = fontSize
        text.color = buffer.int
        val haloColor = buffer.int
        val x = buffer.float
        val y = buffer.float
        val angle = buffer.float
        text.getFontMetrics(metrics)
        // The core places the label's center; the baseline goes half the glyphs' height below it.
        val baseline = -(metrics.ascent + metrics.descent) / 2
        canvas.save()
        canvas.translate(x, y)
        if (angle != 0f) canvas.rotate(Math.toDegrees(angle.toDouble()).toFloat())
        if (haloColor ushr 24 != 0) {
            halo.textSize = fontSize
            halo.color = haloColor
            halo.strokeWidth = fontSize * HALO_STROKE
            canvas.drawText(label, 0f, baseline, halo)
        }
        canvas.drawText(label, 0f, baseline, text)
        canvas.restore()
    }

    private companion object {
        // The halo's stroke as a share of the font size, centered on the glyph outline (WatchCanvas.mm).
        const val HALO_STROKE = 0.24f
    }
}
