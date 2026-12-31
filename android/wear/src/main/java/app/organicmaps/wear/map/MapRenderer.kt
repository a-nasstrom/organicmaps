package app.organicmaps.wear.map

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Matrix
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
    val pin: MapPin? = null,
    /** A navigation or a recording goes on: the map tells only what a hiker reads (wearable::Outing). */
    val isOuting: Boolean = false,
    /** The screen's width beside the panel, pixels. */
    val freeWidthPx: Float = 0f,
    val isRoundScreen: Boolean = false,
    /** Where the map goes: the camera itself when it stays. */
    val cameraEnd: MapCamera = camera,
    val isDragging: Boolean = false,
    /** The uptime of the last zoom by hand, which the ring of scale follows; 0 where none is shown. */
    val zoomedByHandAt: Long = 0,
    /** Where the map keeps the position it follows, x and y in pixels; null once it is moved. */
    val followedPx: FloatArray? = null,
    /** The position is over a card that came on the way. */
    val isOverCard: Boolean = false,
    /** What lies over the map: fours of left, top, right, bottom in pixels. */
    val controls: FloatArray = FloatArray(0),
    /** The minimal panel's of them, which the names keep off. */
    val panelMark: RectF? = null,
    /** The mark of the point being chosen. */
    val pickMark: PickMark? = null,
) {
    /** Fewer frames, and no tiles ahead of the ones needed. */
    val savesPower: Boolean get() = minFrameIntervalSeconds > 0
}

/** The pin a tap dropped; of a route by points with its [letter]. */
internal data class MapPin(val lat: Double, val lon: Double, val letter: String = "")

/** A mark of the user on the map (wearable::UserMark): a saved place, the selection's halo. */
internal data class MapMark(
    val lat: Double,
    val lon: Double,
    val color: Int,
    val name: String,
    val shape: Shape,
    /** A point of the route: larger, over it, its letter inside, as the phone's. */
    val isRoutePoint: Boolean = false,
    /** Of a route by points, the one tapped: larger, with a ring. */
    val isChosen: Boolean = false,
) {
    /** wearable::MarkShape order. */
    enum class Shape { DOT, HEART, HALO, FINISH }
}

/**
 * Draws the map on a surface from its own thread, as MapModel and MWMWatchMap do on watchOS (see "Smooth movement"
 * in docs/WEARABLES_FEATURES.md): a frame of tiles and the route, bigger than the screen, is composed now and then and
 * recorded into a RenderNode; at every vsync while the map moves, the last frame is replayed on the hardware
 * canvas, moved, turned, scaled and tilted to the camera. The user's marks and the labels are a layer of their own over
 * it: each goes to its place on the frame, upright and in its size; then the position. Tiles are rasterized once and
 * cached.
 * Public methods may be called from the UI thread.
 */
internal class MapRenderer(private val density: Float, private val language: String, pin: Drawable, mark: Drawable) {
    /** Paths end with a slash. Terrain files are kept as on the phone, "<terrain>/<version>/<id>.twm". */
    data class Paths(val maps: String, val terrain: String)

    /** What the tiles show: the style and the layers, as the watchOS app's MapModel applies them to MWMWatchMap. */
    data class Look(
        val outdoors: Boolean = false,
        val view: View = View.LIGHT,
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
    private val margin = (FRAME_MARGIN_DP * density).roundToInt()
    private val labels = LabelPainter(mark)
    private val positionPainter = PositionPainter(density)
    private val userPainter = UserPainter()
    private val pinPainter = PinPainter(pin, density)
    private val pickMarkPainter = MarkPartsPainter(density, WearMapNative::nativePickMark)
    private val scaleRing = ScaleRingPainter(density, handler, ::requestDisplay)
    val direction = DirectionPainter(density, ::requestDisplay)
    private val main = Handler(Looper.getMainLooper())

    /** Told of each frame composed, on the main thread; set there. */
    @Volatile
    var onFrame: (() -> Unit)? = null

    // Main thread: tells the latest search's results from an earlier one's.
    private var searchNumber = 0

    private val tiles = MapTiles(margin)
    private val tilesLater = Runnable { renderTiles() }

    // The last composed frame: recorded flat, in the shape for its camera; none before the first.
    private var frame = RenderNode("MapFrame")
    private var shape: FrameShape? = null
    private val frameToScreen = Matrix()
    private var lastCompose = 0L
    private var needsCompose = true

    // The other one, to record the next frame in while the last one is shown.
    private var nextFrame = RenderNode("MapFrame")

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

    /** Draws the tiles of the scene for a screen of this size while its surface is not there yet. */
    fun drawAhead(width: Int, height: Int) {
        handler.post {
            if (surface != null) return@post
            widthPx = width
            heightPx = height
            renderTiles()
        }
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

    // What is drawn over the map changed: the frame is composed again.
    fun changeMap(change: (map: Long) -> Unit) {
        handler.post {
            if (map == 0L) return@post
            change(map)
            needsCompose = true
            requestDisplay()
        }
    }

    /**
     * The planned route with its [parts] and the approach to its start as latitude and longitude pairs; empty ones
     * clear them.
     */
    fun setRoute(route: FloatArray, approach: FloatArray, parts: RouteParts = RouteParts.NONE) {
        changeMap {
            WearMapNative.nativeSetRoute(map, route, parts.breaks, parts.ground, parts.name)
            WearMapNative.nativeSetApproach(map, approach)
        }
    }

    /** The marks dropped on the outing, latitude and longitude pairs in their order: badges over the map's labels. */
    fun setOutingMarks(latLons: FloatArray) {
        changeMap {
            WearMapNative.nativeSetOutingMarks(map, latLons)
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
        changeMap {
            WearMapNative.nativeSetHighlight(map, latLons, counts, argb)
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
        changeMap {
            WearMapNative.nativeSetTracks(
                map,
                latLons,
                IntArray(lines.size) { lines[it].first.size / 2 },
                IntArray(lines.size) { lines[it].second },
            )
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
                marks.indexOfFirst { it.isChosen },
            )
            needsCompose = true
            requestDisplay()
        }
    }

    /** The legs of a route by points (DraftNative.nativeLines); empty ones clear them. */
    fun setDraft(lines: ByteArray) {
        changeMap {
            WearMapNative.nativeSetDraft(map, lines)
        }
    }

    /**
     * The named icon or label of the last frame nearest to a point of the map, within a fingertip of `radiusPx`
     * screen pixels at the camera's `zoom`, as MapModel.tap on watchOS: the labels are those of the frame, in its
     * pixels. The answer comes on the main thread.
     */
    fun pick(lat: Double, lon: Double, radiusPx: Float, zoom: Double, onResult: (MapPlace?) -> Unit) =
        askFrame(lat to lon, zoom, onResult) { map, (x, y), scale ->
            val radius = radiusPx * scale
            readPlace(WearMapNative.nativePlaceAt(map, x, y, radius, ICON_RADIUS_DP * density), radius)
        }

    /**
     * As [ask], about a [point] of the map in the last frame, given in its pixels with how many of them a pixel of the
     * screen is at the camera's [zoom].
     */
    fun <T> askFrame(
        point: Pair<Double, Double>,
        zoom: Double,
        onResult: (T?) -> Unit,
        question: (map: Long, point: FloatArray, scale: Float) -> T?,
    ) = ask(onResult) { map ->
        shape?.let { shape ->
            val scale = 2.0.pow(shape.ground.zoom - zoom).toFloat()
            question(map, shape.toFrame(point.first, point.second, tileSizePx), scale)
        }
    }

    /** What the place page tells about the object the last [pick] or [pickPoint] found, on the main thread. */
    fun pickedInfo(onResult: (PlaceInfo?) -> Unit) =
        ask(onResult) { map -> PlaceInfo.read(WearMapNative.nativePickedInfo(map, language)) }

    /** Meters above the sea from the terrain files, null where there are none; on the main thread. */
    fun elevation(lat: Double, lon: Double, onResult: (Double?) -> Unit) =
        ask(onResult) { map -> WearMapNative.nativeElevation(map, lat, lon).takeUnless { it.isNaN() } }

    /** The map of the catalog covering the point when it is not on the watch, on the main thread. */
    fun missingMapAt(lat: Double, lon: Double, onResult: (MissingMap?) -> Unit) =
        ask(onResult) { map -> MissingMap.read(WearMapNative.nativeMissingMapAt(map, lat, lon)) }

    /**
     * The render thread asks the core's map, once it is there, and the answer comes on the main thread: null without a
     * map.
     */
    fun <T> ask(onResult: (T?) -> Unit, question: (map: Long) -> T?) {
        handler.post {
            val answer = if (map != 0L) question(map) else null
            main.post { onResult(answer) }
        }
    }

    /** Something is drawn to ask about. Render thread. */
    val hasFrame: Boolean get() = shape != null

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
            shape = null
            needsCompose = true
            tiles.recycle()
        }
    }

    fun release() {
        handler.post {
            Choreographer.getInstance().removeFrameCallback(displayCallback)
            handler.removeCallbacksAndMessages(null)
            frame.discardDisplayList()
            if (map != 0L) WearMapNative.nativeDestroy(map)
            map = 0L
            tiles.recycle()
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
        if (!force && old.outdoors == new.outdoors && old.view == new.view) return false
        positionPainter.setColors(Palette.of(new.view))
        scaleRing.setColors(Palette.of(new.view))
        // The views' symbols differ.
        if (WearMapNative.nativeSetStyle(map, new.outdoors, new.view.ordinal) || force) {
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
        scaleRing.update(current.zoomedByHandAt)
        tiles.follow(current)
        if (current.drawsMap) updateFrame(current)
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
        renderTiles()
        if (current.drawsMap && !current.isMoving && shape?.isSameView(current.camera) == false) {
            // At rest the frame is composed for the camera: turned or scaled it is blurred, its labels tilt.
            needsCompose = true
            requestDisplay()
        }
    }

    // The tiles still missing where the map goes, if it is time for them, and a frame with them. While the map moves,
    // one for each picture: it goes on at the screen's rate.
    private fun renderTiles() {
        handler.removeCallbacks(tilesLater)
        val current = scene
        if (map == 0L || widthPx == 0 || !current.drawsMap) return
        val isAhead = surface == null
        // One by one ahead of the surface: the main thread waits for this one when it comes.
        when (tiles.render(map, current, widthPx, heightPx, if (current.isMoving || isAhead) 0 else TILES_BATCH_MS)) {
            MapTiles.Rendered.AWAITED -> if (isAhead) {
                handler.post(tilesLater)
            } else {
                needsCompose = true
                requestDisplay()
            }

            MapTiles.Rendered.AHEAD -> if (!isAhead) handler.post(tilesLater)

            MapTiles.Rendered.NOTHING -> if (!isAhead) {
                val wait = tiles.millisToNext(current)
                if (wait > 0) handler.postDelayed(tilesLater, wait)
            }
        }
    }

    private fun updateFrame(current: MapScene) {
        if (setOuting(current)) needsCompose = true
        if (isComposeDue(current)) composeWhenAllowed(current)
    }

    // Whether the labels change with it.
    private fun setOuting(current: MapScene): Boolean {
        val position = current.position
        return WearMapNative.nativeSetOuting(
            map,
            current.isOuting,
            position != null,
            position?.lat ?: 0.0,
            position?.lon ?: 0.0,
            current.freeWidthPx,
            current.isRoundScreen,
            widthPx,
            heightPx,
        )
    }

    // While the map moves, at most 15 frames a second are composed: the last one follows in between, unless there is
    // something to see around it.
    private fun composeWhenAllowed(current: MapScene) {
        val follows = current.isMoving && shape?.fills(current.camera, widthPx, heightPx, tileSizePx, 0f) == true
        val interval = maxOf(current.minFrameIntervalSeconds, if (follows) DRAG_FRAME_INTERVAL_S else 0.0)
        val wait = lastCompose + (interval * MS_PER_S).toLong() - SystemClock.uptimeMillis()
        if (wait <= 0 || shape == null) {
            compose(current)
        } else {
            handler.postDelayed({ requestDisplay() }, wait)
        }
    }

    private fun isComposeDue(current: MapScene): Boolean {
        // A picture without the map, as the black one of a dimmed screen, drops the frame's recording: there is no last
        // frame then, and the next one does not wait.
        if (!frame.hasDisplayList()) shape = null
        return needsCompose || shape?.isEnough(frameCamera(current), widthPx, heightPx, tileSizePx) != true
    }

    // What the next frame is composed for: the camera now, but zooming out ahead of it.
    private fun frameCamera(current: MapScene): MapCamera {
        val end = current.cameraEnd
        val zoom = WearMapNative.nativeFrameZoom(current.camera.zoom, end.zoom, shape?.ground?.zoom ?: Double.NaN)
        val tilt = if (zoom < current.camera.zoom) end.tilt else current.camera.tilt
        return current.camera.copy(zoom = zoom, tilt = tilt)
    }

    // The tiles of the screen and its margin, recorded once for the camera, and the labels placed for it.
    private fun compose(current: MapScene) {
        val camera = frameCamera(current)
        Trace.beginSection("Frame")
        needsCompose = false
        lastCompose = SystemClock.uptimeMillis()
        val shape = FrameShape.of(camera, widthPx, heightPx, margin)
        nextFrame.setPosition(0, 0, shape.width, shape.height)
        val canvas = nextFrame.beginRecording(shape.width, shape.height)
        try {
            canvas.drawColor(tiles.background)
            tiles.draw(canvas, map, camera, widthPx, heightPx)
            drawUserFrame(canvas, camera)
        } finally {
            nextFrame.endRecording()
            Trace.endSection()
        }
        frame = nextFrame.also { nextFrame = frame }
        nextFrame.discardDisplayList()
        Trace.beginSection("Labels")
        val movedLabels = placeLabels(camera)
        Trace.endSection()
        this.shape = shape
        handler.removeCallbacks(labelsAgain)
        if (movedLabels) handler.postDelayed(labelsAgain, LABELS_DELAY_MS)
        if (onFrame != null) main.post { onFrame?.invoke() }
    }

    private fun isNameWhole(current: MapScene, rect: RectF): Boolean = WearMapNative.nativeIsNameWhole(
        widthPx,
        heightPx,
        current.isRoundScreen,
        widthPx - current.freeWidthPx,
        CLOCK_HEIGHT_DP * density,
        rect.left,
        rect.top,
        rect.right,
        rect.bottom,
    )

    // The last frame where the camera shows its center now, then the position over it.
    private fun drawScene(canvas: Canvas, current: MapScene) {
        val camera = current.camera
        canvas.drawColor(tiles.background)
        val position = current.position?.let { camera.toScreen(it.lat, it.lon, widthPx, heightPx, tileSizePx) }
        shape?.let { shape ->
            shape.toScreen(frameToScreen, camera, widthPx, heightPx, tileSizePx)
            canvas.save()
            canvas.concat(frameToScreen)
            canvas.drawRenderNode(frame)
            canvas.restore()
            userPainter.drawMarks(canvas, frameToScreen)
            labels.draw(canvas, frameToScreen, shape.turn(camera), symbols) {
                val isUnderMark = current.panelMark?.let { mark -> RectF.intersects(mark, it) } == true
                !isUnderMark && isNameWhole(current, it) && positionPainter.isClearOf(position, it)
            }
        }
        val size = MapSize(widthPx, heightPx, tileSizePx, look.largeFont)
        // Over a card what is behind the position, a stop asked about, is looked at, or the name has no room.
        val named = position.takeUnless { current.isOverCard }
        direction.prepare(current, size, map, labels.wayNameFrame(named))
        val wayName = labels.placeWayName(named, direction.frames) { isNameWhole(current, it) }
        scaleRing.draw(canvas, current, size, position, listOfNotNull(wayName, direction.textFrame))
        direction.draw(canvas, look.view)
        current.position?.let { mark ->
            val point = position ?: return@let
            val metersPerPx =
                EARTH_METERS_PER_DEGREE * cos(Math.toRadians(mark.lat)) / MapCamera.pxPerUnit(tileSizePx, camera.zoom)
            labels.drawWayName(canvas)
            val radius = mark.accuracyMeters / metersPerPx
            val shown = WearMapNative.nativeAccuracyRadius(radius, widthPx.toDouble(), heightPx.toDouble())
            positionPainter.draw(canvas, mark, point[0], point[1], shown.toFloat())
        }
        current.pin?.let { pin ->
            val point = camera.toScreen(pin.lat, pin.lon, widthPx, heightPx, tileSizePx)
            pinPainter.draw(canvas, point[0], point[1], pin.letter)
        }
        current.pickMark?.let { pickMarkPainter.draw(canvas, look.view, it.hasTarget, it.x to it.y) }
    }

    private fun drawUserFrame(canvas: Canvas, camera: MapCamera) {
        val bytes =
            WearMapNative.nativeUserFrame(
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
        userPainter.draw(canvas, bytes)
    }

    // Whether they were moved with the map instead of placed for it.
    private fun placeLabels(camera: MapCamera): Boolean {
        val bytes =
            WearMapNative.nativePlaceOverlays(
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
                labels.measurer,
            )
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val moved = buffer.get().toInt() != 0
        labels.read(buffer)
        return moved
    }

    private companion object {
        const val TAG = "MapRenderer"
        const val DEFAULT_ZOOM = 15.0
        const val TILES_BATCH_MS = 100L

        // MapModel.swift: frames 48 points bigger on each side, at most 15 a second while moving; the labels
        // placed again 0.2 s after they last moved with the map.
        const val FRAME_MARGIN_DP = 48f
        const val DRAG_FRAME_INTERVAL_S = 1.0 / 15

        const val LABELS_DELAY_MS = 200L
        const val MS_PER_S = 1000.0
        const val EARTH_METERS_PER_DEGREE = 111_320.0

        // nativeCountryMapsBounds: south-west and north-east, empty without country maps.
        const val BOUNDS_FIELDS = 4

        // MWMWatchMap.placeAtPoint: an icon of the map reaches about 8 points from its center.
        const val ICON_RADIUS_DP = 8f
    }
}

/** The app's time at the top of the screen (AppScaffold): no name of a place goes under it, nor the ring's text. */
internal const val CLOCK_HEIGHT_DP = 20f
