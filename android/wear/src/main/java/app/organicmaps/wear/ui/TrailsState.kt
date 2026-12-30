package app.organicmaps.wear.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.map.MapModel
import app.organicmaps.wear.map.MapRenderer
import app.organicmaps.wear.route.Loop
import app.organicmaps.wear.route.LoopRequest
import app.organicmaps.wear.route.Navigator
import app.organicmaps.wear.route.RouteType
import app.organicmaps.wear.route.RouterThread
import app.organicmaps.wear.route.Trail
import app.organicmaps.wear.route.TrailShape
import app.organicmaps.wear.route.WorkoutSummary
import app.organicmaps.wear.route.follow
import app.organicmaps.wear.route.loop
import app.organicmaps.wear.route.routeTo
import app.organicmaps.wear.route.wantedEnd
import app.organicmaps.wear.route.wayFrom
import app.organicmaps.wear.ui.ScreenLists.PlaceAction

/**
 * The hiking and cycling routes of the map data around, the one shown on the map and the round trips looked for, as
 * AppModel's on watchOS. Main thread; the core reads them on the router's.
 */
internal class TrailsState(
    private val navigator: Navigator,
    private val router: RouterThread,
    private val model: MapModel,
    private val renderer: MapRenderer,
) {
    /**
     * The trails under a finger on the map, the shown one among them, and where it was tapped; one from the list was
     * not.
     */
    data class Preview(val trails: List<Trail>, val index: Int = 0, val entry: Pair<Double, Double>? = null) {
        val trail: Trail get() = trails[index]

        fun flipped(by: Int) = copy(index = (index + by).mod(trails.size))
    }

    /** Around the user, else the map's middle, the nearest first; null while they are looked for. */
    var nearby by mutableStateOf<List<Trail>?>(null)
        private set

    /** Of the trails seen on the screens, as they are read; one that cannot be read stays without. */
    private val shapes = mutableStateMapOf<String, TrailShape>()

    /** A trail or a way walked is on the map with its buttons. */
    val isShowing: Boolean get() = preview != null || way != null

    var preview by mutableStateOf<Preview?>(null)
        private set

    /** The shape of the previewed trail, with the tapped point on its heights. */
    var previewShape by mutableStateOf<TrailShape?>(null)
        private set

    /** The one whose route is being planned: on the map in its color, as the previewed one. */
    private var planned: Trail? = null
    private var highlighted: Any? = null

    /** The way of an earlier workout, shown until a tap on the map. */
    var way by mutableStateOf<WorkoutSummary?>(null)
        private set

    /** The round trips found; null before a search. */
    var loops by mutableStateOf<List<Loop>?>(null)
        private set

    /** The one of them planned last. */
    var chosenLoop by mutableStateOf<Loop?>(null)
        private set

    /** The share of the search done; null when none goes on. */
    var loopProgress by mutableStateOf<Double?>(null)
        private set
    var loopRequest: LoopRequest? = null
        private set
    private var search = 0

    /** A trail or a way is followed: not the points of a route any more. */
    var onNewWay: (() -> Unit)? = null

    /** A trail's point is an end of the round trip to look for: back to its settings. */
    var onLoopEndTaken: (() -> Unit)? = null

    fun find() {
        nearby = null
        val (lat, lon) = model.myPosition() ?: (model.lat to model.lon)
        router.run({ Trail.readAll(RouterNative.nativeFindTrails(it, lat, lon, NEARBY_M)) }) {
            nearby = it.orEmpty()
        }
    }

    fun shapeOf(trail: Trail): TrailShape? = shapes[key(trail)]

    /** Reads the trail's lines and heights, once. */
    fun loadShape(trail: Trail, onLoaded: (TrailShape) -> Unit = {}) {
        shapes[key(trail)]?.let {
            onLoaded(it)
            return
        }
        readShape(trail, entry = null) { shape ->
            shapes[key(trail)] = shape
            onLoaded(shape)
        }
    }

    /** The trails drawn under the finger, the nearest first. */
    fun at(
        lat: Double,
        lon: Double,
        radiusMeters: Double,
        isShown: (Trail) -> Boolean,
        onFound: (List<Trail>) -> Unit,
    ) {
        router.run({ Trail.readAll(RouterNative.nativeFindTrails(it, lat, lon, radiusMeters)) }) { found ->
            onFound(found.orEmpty().filter(isShown))
        }
    }

    fun show(newPreview: Preview?) {
        preview = newPreview
        previewShape = null
        way = null
        updateHighlight()
        val trail = newPreview?.trail ?: return
        readShape(trail, newPreview.entry) { if (trail.isSame(preview?.trail)) previewShape = it }
    }

    fun show(workout: WorkoutSummary) {
        show(null)
        way = workout
        updateHighlight()
        model.showArea(workout.track.latLons)
    }

    /** Guidance along the way shown. */
    fun followWay(name: String) {
        val workout = way ?: return
        onNewWay?.invoke()
        navigator.follow(workout, name)
        if (navigator.phase == Navigator.Phase.BUILDING) show(null)
    }

    /** The trail with the card on the screen from end to end. */
    fun showWhole(trail: Trail) = loadShape(trail) { shape ->
        // Not over what was opened meanwhile.
        if (!trail.isSame(preview?.trail)) return@loadShape
        val size = shape.lines.sumOf { it.size }
        if (size == 0) return@loadShape
        val all = FloatArray(size)
        var at = 0
        for (line in shape.lines) {
            line.copyInto(all, at)
            at += line.size
        }
        model.showArea(all)
    }

    /**
     * What the trail's main button does, as the first of a place's (wearable::screen::GetPlaceActions); null while the
     * route is followed.
     */
    val action: PlaceAction?
        get() =
            when {
                !navigator.canChangeRoute -> null
                else -> navigator.wantedAction ?: PlaceAction.ROUTE_TO
            }

    /**
     * "To here" of a trail, a place on the map: to its point nearest to where the way comes from. On it already, that
     * is told and nothing changes.
     */
    fun routeTo(trail: Trail) {
        navigator.trailGoal.find(trail, navigator.wayFrom ?: (model.lat to model.lon)) { goal ->
            // Its card closed or another's meanwhile.
            if (!trail.isSame(preview?.trail)) return@find
            val isEnd = navigator.wantedAction != null
            val isOfLoop = navigator.wantedEnd?.isOfLoop == true
            if (!navigator.routeTo(trail, goal)) return@find
            if (isOfLoop) onLoopEndTaken?.invoke()
            if (!isEnd) onNewWay?.invoke()
            planned(trail)
        }
    }

    /** Guidance along the trail, from the tapped point when it was picked on the map, in its direction or reversed. */
    fun follow(trail: Trail, type: RouteType, isReversed: Boolean) {
        val entry = preview?.takeIf { trail.isSame(it.trail) }?.entry
        onNewWay?.invoke()
        navigator.follow(trail, type, entry, isReversed)
        // Without a position the planning fails at once: the trail stays shown.
        if (navigator.phase == Navigator.Phase.BUILDING) planned(trail)
    }

    // The route's card in place of the trail's, the trail on the map until the route is drawn.
    private fun planned(trail: Trail) {
        planned = trail.takeIf { navigator.phase == Navigator.Phase.BUILDING }
        show(null)
    }

    /** The planned route is drawn, or gone: its trail is not highlighted any more. */
    fun routeChanged() {
        // What was looked at before the navigation is not shown again after it.
        if (navigator.phase == Navigator.Phase.NAVIGATING) {
            if (isShowing) show(null)
            forgetLoops()
        }
        navigator.loop?.takeIf(::isFound)?.let { chosenLoop = it }
        if (planned == null || navigator.phase == Navigator.Phase.BUILDING) return
        planned = null
        updateHighlight()
    }

    fun findLoops(request: LoopRequest) {
        val number = ++search
        forgetLoops()
        loopRequest = request
        loopProgress = 0.0
        router.run({ handle ->
            Loop.readAll(
                RouterNative.nativeFindLoops(
                    handle,
                    request.type.code,
                    request.lat,
                    request.lon,
                    request.meters,
                    request.climb.ordinal,
                    request.surface.ordinal,
                    request.side,
                    request.ends.towards?.lat ?: Double.NaN,
                    request.ends.towards?.lon ?: Double.NaN,
                    object : RouterNative.Progress {
                        override fun onProgress(share: Double) = router.onMain {
                            if (number == search && loopProgress != null) loopProgress = share
                        }
                    },
                ),
            )
        }) { found ->
            if (number != search) return@run
            loopProgress = null
            loops = found.orEmpty()
        }
    }

    fun forgetLoops() {
        loops = null
        chosenLoop = null
    }

    fun isFound(loop: Loop?) = loop != null && loop in loops.orEmpty()

    /** Stopped, by its button or as its screen is left, a search tells nothing: not that there are none here. */
    fun cancelLoops() {
        if (loopProgress == null) return
        ++search
        loopProgress = null
        router.cancel()
    }

    private fun readShape(trail: Trail, entry: Pair<Double, Double>?, onRead: (TrailShape) -> Unit) {
        router.run({
            TrailShape.read(
                RouterNative.nativeTrail(
                    it,
                    trail.map,
                    trail.relation,
                    entry != null,
                    entry?.first ?: 0.0,
                    entry?.second ?: 0.0,
                ),
            )
        }) { shape -> shape?.let(onRead) }
    }

    private fun updateHighlight() {
        val trail = preview?.trail ?: planned
        val line = way.takeIf { trail == null }
        if ((trail ?: line) == highlighted) return
        highlighted = trail ?: line
        if (line != null) {
            renderer.setHighlight(listOf(line.track.latLons), WAY_COLOR)
            return
        }
        if (trail == null) {
            renderer.setHighlight(emptyList(), 0)
            return
        }
        // Another one may be highlighted once it is read.
        loadShape(trail) { if (trail == highlighted) renderer.setHighlight(it.lines, trail.argb) }
    }

    private fun key(trail: Trail) = "${trail.map}/${trail.relation}"

    private companion object {
        const val NEARBY_M = 5000.0

        // The orange of the watchOS app's shown ways.
        const val WAY_COLOR = 0xFFFF9800.toInt()
    }
}
