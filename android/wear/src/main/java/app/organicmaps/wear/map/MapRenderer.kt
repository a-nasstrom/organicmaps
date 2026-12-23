package app.organicmaps.wear.map

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.RenderNode
import android.graphics.drawable.Drawable
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.os.SystemClock
import android.os.Trace
import android.util.Log
import android.view.Choreographer
import android.view.Surface
import app.organicmaps.wear.core.WearCore
import app.organicmaps.wear.core.WearMapNative
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.CountDownLatch
import kotlin.math.cos
import kotlin.math.pow
import kotlin.math.roundToInt

/** What the screen shows now: the camera, the position over the map, whether the map moves, whether it is drawn. */
internal data class MapScene(
    val camera: MapCamera,
    val position: PositionMark? = null,
    /** Dragged, gliding or zoomed just now: frames are composed at most 15 a second. */
    val isMoving: Boolean = false,
    /** Off with the wrist down (Always On), as the watchOS app draws no map then. */
    val drawsMap: Boolean = true,
    /** The least seconds between composed frames, from the core's power plan. */
    val minFrameIntervalSeconds: Double = 0.0,
    /** The pin a tap dropped, latitude and longitude: drawn over the map at the screen's rate, as the position. */
    val pin: Pair<Double, Double>? = null,
)

/** A mark of the user on the map (wearable::UserMark): a saved place, the selection's halo. */
internal data class MapMark(
    val lat: Double,
    val lon: Double,
    val color: Int,
    val name: String,
    val shape: Shape,
    /** A point of the route: larger, over it, its letter inside, as the phone's. */
    val isRoutePoint: Boolean = false,
) {
    /** wearable::MarkShape order. */
    enum class Shape { DOT, HEART, HALO }
}

/**
 * Draws the map on a surface from its own thread, as MapModel and MWMWatchMap do on watchOS (see "Smooth movement"
 * in docs/WEARABLES_FEATURES.md): a frame of tiles and labels, bigger than the screen, is composed now and then and
 * recorded into a RenderNode; at every vsync while the map moves, the last frame is replayed on the hardware
 * canvas, moved, turned and scaled to the camera, the position drawn over it. Tiles are rasterized once and cached.
 * Public methods may be called from the UI thread.
 */
internal class MapRenderer(private val density: Float, private val language: String, pin: Drawable) {
    /** Paths end with a slash. Terrain files are kept as on the phone, "<terrain>/<version>/<id>.twm". */
    data class Paths(val maps: String, val terrain: String)

    /** What the tiles show: the style and the layers, as the watchOS app's MapModel applies them to MWMWatchMap. */
    data class Look(
        val outdoors: Boolean = false,
        val dark: Boolean = false,
        val hikingTrails: Boolean = false,
        val cyclingTrails: Boolean = false,
        val terrain: Boolean = false,
        val largeFont: Boolean = false,
        val imperialUnits: Boolean = false,
        /** wearable::UserLayer::NamePlacement. */
        val namePlacement: Int = 0,
    )

    private val thread = HandlerThread("MapRender").apply { start() }
    private val handler = Handler(thread.looper)

    @Volatile
    private var scene = MapScene(MapCamera(0.0, 0.0, MapCamera.MIN_ZOOM))

    /** The core's tile at zoom 0 for the whole world, once the core is ready; 0 before. */
    @Volatile
    var tileSizePx = 0
        private set

    // Owned by the render thread.
    private var map = 0L

    /** The native map, for the router reading its maps on its own thread; 0 until it starts. */
    @Volatile
    var mapHandle = 0L
        private set
    private var surface: Surface? = null
    private var widthPx = 0
    private var heightPx = 0
    private var displayScheduled = false
    private var look = Look()
    private var symbols: Bitmap? = null
    private var background = DEFAULT_BACKGROUND
    private val margin = (FRAME_MARGIN_DP * density).roundToInt()
    private val rasterizer = TileRasterizer()
    private val labels = LabelPainter()
    private val positionPainter = PositionPainter(density)
    private val userPainter = UserPainter()
    private val pinPainter = PinPainter(pin, density)
    private val main = Handler(Looper.getMainLooper())

    // Main thread: tells the latest search's results from an earlier one's.
    private var searchNumber = 0

    // Missing tiles of the last composed frame and their distances to its middle.
    private val pendingTiles = ArrayList<Pair<TileKey, Float>>()
    private val tileRect = RectF()
    private val fallbackRect = RectF()
    private val tilePaint = Paint(Paint.FILTER_BITMAP_FLAG)

    // Evicted tiles are not recycled: the recorded frame may still draw them. Their pixels go with the last
    // reference.
    private val tiles =
        object : LinkedHashMap<TileKey, Bitmap>(MAX_TILES, LOAD_FACTOR, true) {
            override fun removeEldestEntry(eldest: MutableMap.MutableEntry<TileKey, Bitmap>): Boolean = size > MAX_TILES
        }

    // The last composed frame: recorded for frameCamera on a frameWidth x frameHeight canvas.
    private val frame = RenderNode("MapFrame")
    private var hasFrame = false
    private var frameCamera = scene.camera
    private var frameWidth = 0
    private var frameHeight = 0
    private var lastCompose = 0L
    private var needsCompose = true

    private val displayCallback = Choreographer.FrameCallback { display() }
    private val labelsAgain =
        Runnable {
            needsCompose = true
            requestDisplay()
        }

    /** Starts the core and registers the maps; `onReady` gets the camera that shows them, on the render thread. */
    fun start(context: Context, paths: Paths, onReady: (MapCamera?) -> Unit) {
        val app = context.applicationContext
        handler.post {
            WearCore.init(app)
            map = WearMapNative.nativeCreate(density, language)
            mapHandle = map
            val png = WearMapNative.nativeSymbolsPng(map)
            symbols = BitmapFactory.decodeByteArray(png, 0, png.size)
            WearMapNative.nativeRegisterMaps(map, paths.maps)
            WearMapNative.nativeRegisterTerrain(map, paths.terrain)
            applyLook(look, force = true)
            tileSizePx = WearMapNative.nativeTileSizePx(map)
            val bounds = WearMapNative.nativeCountryMapsBounds(map)
            onReady(
                if (bounds.size == BOUNDS_FIELDS) {
                    MapCamera((bounds[0] + bounds[2]) / 2, (bounds[1] + bounds[3]) / 2, DEFAULT_ZOOM)
                } else {
                    null
                },
            )
            requestDisplay()
        }
    }

    /** The style and the layers; tiles are rendered again for a change. */
    fun setLook(newLook: Look) {
        handler.post { applyLook(newLook, force = false) }
    }

    fun setScene(newScene: MapScene) {
        scene = newScene
        requestDisplay()
    }

    fun setSurface(newSurface: Surface?, width: Int, height: Int) {
        // The surface is gone after the caller returns: wait until the render thread stops drawing on it.
        val done = CountDownLatch(1)
        handler.post {
            surface = newSurface
            widthPx = width
            heightPx = height
            needsCompose = true
            if (newSurface != null) display()
            done.countDown()
        }
        done.await()
    }

    /**
     * What the screens know of the maps on the watch: whether country maps are there, every map's version and the maps
     * whose files could not be read.
     */
    data class MapsInfo(val hasMaps: Boolean, val versions: Map<String, Long>, val broken: Set<String>)

    /**
     * A map downloaded while the app runs, or one to delete; `onDone` gets the maps then, on the main thread. The tiles
     * are drawn again with or without it.
     */
    fun registerMap(path: String, onDone: (MapsInfo) -> Unit) = changeMaps(onDone) {
        // A newer file of a registered map: its old one is forgotten first.
        WearMapNative.nativeDeregisterMap(map, path)
        WearMapNative.nativeRegisterMap(map, path)
    }

    fun deregisterMap(path: String, onDone: (MapsInfo) -> Unit) = changeMaps(onDone) {
        WearMapNative.nativeDeregisterMap(map, path)
    }

    /** Terrain blocks downloaded into the terrain directory are found there. */
    fun registerTerrain(dir: String, onDone: (MapsInfo) -> Unit) = changeMaps(onDone) {
        WearMapNative.nativeRegisterTerrain(map, dir)
    }

    fun deregisterTerrain(ids: List<String>, onDone: (MapsInfo) -> Unit) = changeMaps(onDone) {
        WearMapNative.nativeDeregisterTerrain(map, ids.toTypedArray())
    }

    /** The maps as they are, on the main thread: after [start], when they are registered. */
    fun mapsInfo(onResult: (MapsInfo) -> Unit) {
        handler.post {
            if (map == 0L) return@post
            val info = readMapsInfo()
            main.post { onResult(info) }
        }
    }

    private fun changeMaps(onDone: (MapsInfo) -> Unit, change: () -> Unit) {
        handler.post {
            if (map == 0L) return@post
            change()
            WearMapNative.nativeInvalidateTiles(map)
            tiles.clear()
            needsCompose = true
            requestDisplay()
            val info = readMapsInfo()
            main.post { onDone(info) }
        }
    }

    private fun readMapsInfo() = MapsInfo(
        WearMapNative.nativeCountryMapsBounds(map).size == BOUNDS_FIELDS,
        readVersions(),
        WearMapNative.nativeBrokenMaps(map).toSet(),
    )

    private fun readVersions(): Map<String, Long> {
        val buffer = ByteBuffer.wrap(WearMapNative.nativeMapVersions(map)).order(ByteOrder.LITTLE_ENDIAN)
        return HashMap<String, Long>().apply { repeat(buffer.int) { put(buffer.string(), buffer.double.toLong()) } }
    }

    /** The planned route and the approach to its start as latitude and longitude pairs; empty ones clear them. */
    fun setRoute(route: FloatArray, approach: FloatArray) {
        handler.post {
            if (map == 0L) return@post
            WearMapNative.nativeSetRoute(map, route, approach)
            needsCompose = true
            requestDisplay()
        }
    }

    /** A trail shown over the map in its color, as one selected on the phone; no lines clear it. */
    fun setHighlight(lines: List<FloatArray>, argb: Int) {
        val latLons = FloatArray(lines.sumOf { it.size })
        var at = 0
        for (line in lines) {
            line.copyInto(latLons, at)
            at += line.size
        }
        val counts = IntArray(lines.size) { lines[it].size / 2 }
        handler.post {
            if (map == 0L) return@post
            WearMapNative.nativeSetHighlight(map, latLons, counts, argb)
            needsCompose = true
            requestDisplay()
        }
    }

    /** The tracks of the lists shown, each its lines of latitude and longitude pairs and its color. */
    fun setTracks(tracks: List<Pair<List<FloatArray>, Int>>) {
        val lines = tracks.flatMap { (parts, color) -> parts.map { it to color } }
        val latLons = FloatArray(lines.sumOf { it.first.size })
        var at = 0
        for ((line, _) in lines) {
            line.copyInto(latLons, at)
            at += line.size
        }
        handler.post {
            if (map == 0L) return@post
            WearMapNative.nativeSetTracks(
                map,
                latLons,
                IntArray(lines.size) { lines[it].first.size / 2 },
                IntArray(lines.size) { lines[it].second },
            )
            needsCompose = true
            requestDisplay()
        }
    }

    /** The user's marks; the frame is composed again with them. */
    fun setMarks(marks: List<MapMark>) {
        handler.post {
            WearMapNative.nativeSetMarks(
                map,
                DoubleArray(marks.size) { marks[it].lat },
                DoubleArray(marks.size) { marks[it].lon },
                IntArray(marks.size) { marks[it].color },
                Array(marks.size) { marks[it].name },
                IntArray(marks.size) { marks[it].shape.ordinal },
                BooleanArray(marks.size) { marks[it].isRoutePoint },
            )
            needsCompose = true
            requestDisplay()
        }
    }

    /**
     * The named icon or label of the last frame nearest to a point of the map, within a fingertip of `radiusPx`
     * screen pixels at the camera's `zoom`, as MapModel.tap on watchOS: the labels are those of the frame, in its
     * pixels. The answer comes on the main thread.
     */
    fun pick(lat: Double, lon: Double, radiusPx: Float, zoom: Double, onResult: (MapPlace?) -> Unit) {
        handler.post {
            val place =
                if (hasFrame && map != 0L) {
                    val point = frameCamera.toScreen(lat, lon, frameWidth, frameHeight, tileSizePx)
                    val frameRadius = radiusPx * 2.0.pow(frameCamera.zoom - zoom).toFloat()
                    readPlace(
                        WearMapNative.nativePlaceAt(map, point[0], point[1], frameRadius, ICON_RADIUS_DP * density),
                        frameRadius,
                    )
                } else {
                    null
                }
            main.post { onResult(place) }
        }
    }

    /** What the place page tells about the object the last [pick] found, on the main thread. */
    fun pickedInfo(onResult: (PlaceInfo?) -> Unit) {
        handler.post {
            val info = if (map != 0L) PlaceInfo.read(WearMapNative.nativePickedInfo(map, language)) else null
            main.post { onResult(info) }
        }
    }

    /** Meters above the sea from the terrain files, null where there are none; on the main thread. */
    fun elevation(lat: Double, lon: Double, onResult: (Double?) -> Unit) {
        handler.post {
            val meters = if (map != 0L) WearMapNative.nativeElevation(map, lat, lon).takeUnless { it.isNaN() } else null
            main.post { onResult(meters) }
        }
    }

    /** The map of the catalog covering the point when it is not on the watch, on the main thread. */
    fun missingMapAt(lat: Double, lon: Double, onResult: (MissingMap?) -> Unit) {
        handler.post {
            val missing = if (map != 0L) MissingMap.read(WearMapNative.nativeMissingMapAt(map, lat, lon)) else null
            main.post { onResult(missing) }
        }
    }

    /**
     * The phone's search around the map's center, as MWMWatchSearch: the results so far come on the main thread,
     * the last time finished; a search cancels the one before, whose results do not come any more.
     */
    fun search(
        query: String,
        isCategory: Boolean,
        position: Pair<Double, Double>?,
        center: Pair<Double, Double>,
        onResults: (List<FoundPlace>, Boolean) -> Unit,
    ) {
        val number = ++searchNumber
        handler.post {
            if (map == 0L) return@post
            val listener =
                WearMapNative.SearchListener { bytes, finished ->
                    val found = FoundPlace.read(bytes)
                    main.post { if (searchNumber == number) onResults(found, finished) }
                }
            WearMapNative.nativeSearch(
                map,
                query,
                isCategory,
                position != null,
                position?.first ?: 0.0,
                position?.second ?: 0.0,
                center.first,
                center.second,
                listener,
            )
        }
    }

    fun cancelSearch() {
        ++searchNumber
        handler.post { if (map != 0L) WearMapNative.nativeCancelSearch(map) }
    }

    /** What an outing of the history is called: its name, else the place nearest its start; told on the main thread. */
    fun outingName(name: String, lat: Double, lon: Double, onName: (String) -> Unit) {
        handler.post {
            if (map == 0L) return@post
            val result = WearMapNative.nativeOutingName(map, name, lat, lon)
            main.post { onName(result) }
        }
    }

    /** A found place's object, for [pickedInfo] after it. */
    fun pickFound(place: FoundPlace) {
        handler.post { if (map != 0L) WearMapNative.nativePickFound(map, place.lat, place.lon) }
    }

    private fun readPlace(bytes: ByteArray, radiusPx: Float): MapPlace? {
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        if (buffer.get().toInt() == 0) return null
        return MapPlace(
            name = buffer.string(),
            lat = buffer.double,
            lon = buffer.double,
            distanceShare = (buffer.float / radiusPx).toDouble(),
            isObject = buffer.get().toInt() != 0,
        )
    }

    /** Frees the frame and the cached tiles when the screen is hidden; they are drawn again when it comes back. */
    fun trimMemory() {
        handler.post {
            frame.discardDisplayList()
            hasFrame = false
            needsCompose = true
            tiles.values.forEach { it.recycle() }
            tiles.clear()
        }
    }

    fun release() {
        handler.post {
            Choreographer.getInstance().removeFrameCallback(displayCallback)
            handler.removeCallbacksAndMessages(null)
            frame.discardDisplayList()
            if (map != 0L) WearMapNative.nativeDestroy(map)
            map = 0L
            tiles.values.forEach { it.recycle() }
            tiles.clear()
            thread.quitSafely()
        }
    }

    // As MWMWatchMap's setters: each that changes the tiles drops them; the last frame stays until new ones come.
    private fun applyLook(newLook: Look, force: Boolean) {
        val old = look
        look = newLook
        if (map == 0L) return
        val styled = applyStyle(old, newLook, force)
        val layered = applyLayers(old, newLook, force)
        if (!styled && !layered) return
        tiles.clear()
        needsCompose = true
        requestDisplay()
    }

    private fun applyStyle(old: Look, new: Look, force: Boolean): Boolean {
        if (!force && old.outdoors == new.outdoors && old.dark == new.dark) return false
        positionPainter.setColors(Palette.of(View.of(new.dark)))
        // The light and the dark symbols differ.
        if (WearMapNative.nativeSetStyle(map, new.outdoors, new.dark) || force) {
            val png = WearMapNative.nativeSymbolsPng(map)
            symbols = BitmapFactory.decodeByteArray(png, 0, png.size)
        }
        return true
    }

    private fun applyLayers(old: Look, new: Look, force: Boolean): Boolean {
        val changes =
            listOf(
                (old.hikingTrails != new.hikingTrails || old.cyclingTrails != new.cyclingTrails) to {
                    WearMapNative.nativeSetTrails(map, new.hikingTrails, new.cyclingTrails)
                },
                (old.terrain != new.terrain) to { WearMapNative.nativeSetTerrain(map, new.terrain) },
                (old.largeFont != new.largeFont) to { WearMapNative.nativeSetLargeFont(map, new.largeFont) },
                (old.namePlacement != new.namePlacement) to {
                    WearMapNative.nativeSetNamePlacement(map, new.namePlacement)
                },
                (old.imperialUnits != new.imperialUnits) to {
                    // The contour lines' heights and what the core formats.
                    WearMapNative.nativeSetImperialUnits(new.imperialUnits)
                    WearMapNative.nativeInvalidateTiles(map)
                },
            )
        var changed = false
        for ((isChanged, apply) in changes) {
            if (force || isChanged) {
                apply()
                changed = true
            }
        }
        return changed
    }

    // Changes until the next vsync go into one frame; nothing is drawn while nothing changes.
    private fun requestDisplay() {
        handler.post {
            if (!displayScheduled && surface != null && map != 0L) {
                displayScheduled = true
                Choreographer.getInstance().postFrameCallback(displayCallback)
            }
        }
    }

    private fun display() {
        displayScheduled = false
        val target = surface ?: return
        if (map == 0L || widthPx == 0 || heightPx == 0) return
        val current = scene
        if (current.drawsMap && isComposeDue(current)) composeWhenAllowed(current)
        val canvas =
            try {
                target.lockHardwareCanvas()
            } catch (e: IllegalStateException) {
                Log.w(TAG, "Cannot draw the map", e)
                return
            }
        try {
            if (current.drawsMap) drawScene(canvas, current) else canvas.drawColor(Color.BLACK)
        } finally {
            target.unlockCanvasAndPost(canvas)
        }
        if (!current.drawsMap) return
        if (pendingTiles.isNotEmpty()) {
            renderPendingTiles()
            needsCompose = true
            requestDisplay()
        } else if (!current.isMoving && isTransformed(current.camera)) {
            // At rest the frame is composed for the camera: turned or scaled it is blurred, its labels tilt.
            needsCompose = true
            requestDisplay()
        }
    }

    // While the map moves, at most 15 frames a second are composed: the last one follows in between.
    private fun composeWhenAllowed(current: MapScene) {
        val interval = maxOf(current.minFrameIntervalSeconds, if (current.isMoving) DRAG_FRAME_INTERVAL_S else 0.0)
        val wait = lastCompose + (interval * MS_PER_S).toLong() - SystemClock.uptimeMillis()
        if (wait <= 0 || !hasFrame) {
            compose(current.camera)
        } else {
            handler.postDelayed({ requestDisplay() }, wait)
        }
    }

    private fun isComposeDue(current: MapScene): Boolean = needsCompose ||
        !hasFrame ||
        frameWidth != widthPx + 2 * margin ||
        frameHeight != heightPx + 2 * margin ||
        frameCamera.zoom != current.camera.zoom ||
        !frameCoversScreen(current.camera)

    private fun isTransformed(camera: MapCamera): Boolean =
        frameCamera.heading != camera.heading || frameCamera.zoom != camera.zoom

    /** The last frame, moved to the camera, still fills the screen with half of its margin to spare. */
    private fun frameCoversScreen(camera: MapCamera): Boolean {
        val spare = margin / 2f
        val w = widthPx.toFloat()
        val h = heightPx.toFloat()
        val corners = arrayOf(0f to 0f, w to 0f, 0f to h, w to h)
        return corners.all { (x, y) ->
            val point = camera.fromScreen(x, y, widthPx, heightPx, tileSizePx)
            val inFrame = frameCamera.toScreen(point[0], point[1], frameWidth, frameHeight, tileSizePx)
            inFrame[0] in spare..frameWidth - spare && inFrame[1] in spare..frameHeight - spare
        }
    }

    // The tiles and labels of the screen and its margin, recorded once for the camera.
    private fun compose(camera: MapCamera) {
        Trace.beginSection("Frame")
        needsCompose = false
        lastCompose = SystemClock.uptimeMillis()
        frameWidth = widthPx + 2 * margin
        frameHeight = heightPx + 2 * margin
        frameCamera = camera
        frame.setPosition(0, 0, frameWidth, frameHeight)
        val canvas = frame.beginRecording(frameWidth, frameHeight)
        var movedLabels = false
        try {
            canvas.drawColor(background)
            drawTiles(canvas, camera)
            drawUserFrame(canvas, camera)
            Trace.beginSection("Labels")
            movedLabels = drawLabels(canvas, camera)
            Trace.endSection()
        } finally {
            frame.endRecording()
            Trace.endSection()
        }
        hasFrame = true
        handler.removeCallbacks(labelsAgain)
        if (movedLabels) handler.postDelayed(labelsAgain, LABELS_DELAY_MS)
    }

    // The last frame where the camera shows its center now, then the position over it.
    private fun drawScene(canvas: Canvas, current: MapScene) {
        val camera = current.camera
        canvas.drawColor(background)
        if (hasFrame) {
            val ks = MapCamera.pxPerUnit(tileSizePx, camera.zoom)
            val kf = MapCamera.pxPerUnit(tileSizePx, frameCamera.zoom)
            canvas.save()
            canvas.translate(widthPx / 2f + camera.centerOffsetXPx, heightPx / 2f + camera.centerOffsetYPx)
            canvas.rotate(-camera.heading.toFloat())
            canvas.translate(
                ((frameCamera.lon - camera.lon) * ks).toFloat(),
                ((MapCamera.latToY(camera.lat) - MapCamera.latToY(frameCamera.lat)) * ks).toFloat(),
            )
            val scale = (ks / kf).toFloat()
            canvas.scale(scale, scale)
            canvas.rotate(frameCamera.heading.toFloat())
            canvas.translate(
                -(frameWidth / 2f + frameCamera.centerOffsetXPx),
                -(frameHeight / 2f + frameCamera.centerOffsetYPx),
            )
            canvas.drawRenderNode(frame)
            canvas.restore()
        }
        current.position?.let { mark ->
            val point = camera.toScreen(mark.lat, mark.lon, widthPx, heightPx, tileSizePx)
            val metersPerPx =
                EARTH_METERS_PER_DEGREE * cos(Math.toRadians(mark.lat)) / MapCamera.pxPerUnit(tileSizePx, camera.zoom)
            positionPainter.draw(canvas, mark, point[0], point[1], (mark.accuracyMeters / metersPerPx).toFloat())
        }
        current.pin?.let { (lat, lon) ->
            val point = camera.toScreen(lat, lon, widthPx, heightPx, tileSizePx)
            pinPainter.draw(canvas, point[0], point[1])
        }
    }

    private fun drawUserFrame(canvas: Canvas, camera: MapCamera) {
        val bytes =
            WearMapNative.nativeUserFrame(
                map,
                camera.lat,
                camera.lon,
                camera.zoom,
                frameWidth,
                frameHeight,
                camera.heading,
                camera.centerOffsetXPx,
                camera.centerOffsetYPx,
            )
        userPainter.draw(canvas, bytes)
    }

    // Tiles go to their north-up square, turned by the heading around the center's point on the frame.
    private fun drawTiles(canvas: Canvas, camera: MapCamera) {
        val space =
            WearMapNative.nativeVisibleTiles(
                map,
                camera.lat,
                camera.lon,
                camera.zoom,
                frameWidth,
                frameHeight,
                camera.heading,
                camera.centerOffsetXPx,
                camera.centerOffsetYPx,
            )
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

    private fun drawLabels(canvas: Canvas, camera: MapCamera): Boolean {
        val bytes =
            WearMapNative.nativePlaceOverlays(
                map,
                camera.lat,
                camera.lon,
                camera.zoom,
                frameWidth,
                frameHeight,
                camera.heading,
                camera.centerOffsetXPx,
                camera.centerOffsetYPx,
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
        pendingTiles.clear()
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

        // 512 x 512 tiles of 1 MB each, as on watchOS.
        const val MAX_TILES = 24
        const val LOAD_FACTOR = 0.75f
        const val MAX_FALLBACK_LEVELS = 3
        const val TILES_BATCH_MS = 100L

        // MapModel.swift: frames 48 points bigger on each side, at most 15 a second while moving; the labels
        // placed again 0.2 s after they last moved with the map.
        const val FRAME_MARGIN_DP = 48f
        const val DRAG_FRAME_INTERVAL_S = 1.0 / 15
        const val LABELS_DELAY_MS = 200L
        const val MS_PER_S = 1000.0
        const val DEFAULT_BACKGROUND = 0xFFEEEEEE.toInt()
        const val EARTH_METERS_PER_DEGREE = 111_320.0

        // nativeCountryMapsBounds: south-west and north-east, empty without country maps.
        const val BOUNDS_FIELDS = 4

        // MWMWatchMap.placeAtPoint: an icon of the map reaches about 8 points from its center.
        const val ICON_RADIUS_DP = 8f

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
