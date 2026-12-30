package app.organicmaps.wear.route

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.core.OtherWaysNative
import app.organicmaps.wear.core.RouterNative
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.atomic.AtomicBoolean

/** Another way than the planned route, longer than it by [moreMinutes]: less than 0 when faster. */
internal class OtherWay(
    /** Latitude and longitude pairs. */
    val line: FloatArray,
    val moreMinutes: Int,
)

/** As the core tells them, for the map too (WearRouter::GetOtherWays). */
internal class FoundWays(val bytes: ByteArray = ByteArray(0)) {
    /** Two at most. */
    val ways: List<OtherWay> = if (bytes.isEmpty()) emptyList() else read()

    private fun read(): List<OtherWay> {
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        return List(buffer.int) {
            val line = buffer.latLons()
            // Its own parts are for its label.
            repeat(buffer.int) { buffer.latLons() }
            OtherWay(line, buffer.int)
        }
    }
}

/**
 * The other ways of the route planned (wearable::OtherWays), as on watchOS: looked for only when asked, one after
 * another on the router's thread. [planned] is the route while it may have them. Main thread.
 */
internal class OtherWays(
    private val router: RouterThread,
    private val planned: () -> RouteData?,
    private val onChosen: (Chosen) -> Unit,
) {
    /** The route now, and the maps missing along it. */
    class Chosen(val route: RouteData, val missing: List<String>)

    var found by mutableStateOf(FoundWays())
        private set
    var isSearching by mutableStateOf(false)
        private set

    /** That there are none: for a moment. */
    var tellsNone by mutableStateOf(false)
        private set

    // The router has another way already, the rest here not yet; Go waits for it.
    private var isTaking = false
    private var onTaken: (() -> Unit)? = null

    /** The map shows them. */
    var onFound: ((FoundWays) -> Unit)? = null

    // Nothing is left to look for.
    private var isSearched = false

    // Of the search going on: it ends before the next one starts too.
    private var stops: AtomicBoolean? = null
    private val main = Handler(Looper.getMainLooper())
    private val endNone = Runnable { tellsNone = false }

    val mayHaveWays: Boolean get() = planned() != null

    /** Asked for: they come one after another, or it is told for a moment that there are none. */
    fun find() {
        if (!mayHaveWays || isSearching || found.ways.isNotEmpty()) return
        if (isSearched) tellNone() else findNext()
    }

    private fun findNext() {
        val stopped = AtomicBoolean()
        stops = stopped
        isSearching = true
        router.run({ handle ->
            if (stopped.get()) null else OtherWaysNative.nativeFind(handle) to foundOnThread(handle)
        }) { answer ->
            if (stopped.get()) return@run
            val (isFound, ways) = answer ?: (false to found)
            if (isFound) {
                show(ways)
                return@run findNext()
            }
            stops = null
            isSearching = false
            isSearched = true
            if (ways.ways.isEmpty()) tellNone()
        }
    }

    private fun foundOnThread(handle: Long) = FoundWays(OtherWaysNative.nativeFound(handle))

    private fun show(ways: FoundWays) {
        found = ways
        onFound?.invoke(ways)
    }

    private fun tellNone() {
        tellsNone = true
        main.removeCallbacks(endNone)
        main.postDelayed(endNone, TOLD_MS)
    }

    private fun stop() {
        val search = stops ?: return
        search.set(true)
        stops = null
        router.cancel()
    }

    /** The route changes, starts or goes: the search ends and the ways found go. */
    fun drop() {
        if (!isSearching && !isSearched && found.ways.isEmpty()) return
        stop()
        main.removeCallbacks(endNone)
        tellsNone = false
        isSearching = false
        isSearched = false
        if (found.ways.isNotEmpty()) show(FoundWays())
        router.run(OtherWaysNative::nativeClear) {}
    }

    /** It becomes the route and the route takes its place; the search for one more goes on. */
    fun choose(index: Int) {
        val route = planned()
        if (route == null || isTaking || index !in found.ways.indices) return
        val wasSearching = isSearching
        stop()
        isTaking = true
        onTaken = null
        router.run({ handle ->
            OtherWaysNative.nativeChoose(handle, index)
            val missing = RouterNative.nativeMissingMapsAlongRoute(handle).toList()
            // The approach is the same.
            RouteData.of(handle)?.let {
                it.isApproachKnown = route.isApproachKnown
                Chosen(it, missing) to foundOnThread(handle)
            }
        }) { answer ->
            isTaking = false
            // Another was planned meanwhile, or none.
            if (planned() !== route || answer == null) return@run
            onChosen(answer.first)
            show(answer.second)
            val start = onTaken
            if (start != null) {
                start()
            } else if (wasSearching) {
                findNext()
            }
        }
    }

    /** Another way is being taken: [then] is called with it, unless the route changes meanwhile. */
    fun isAwaited(then: () -> Unit): Boolean {
        if (isTaking) onTaken = then
        return isTaking
    }

    private companion object {
        const val TOLD_MS = 4000L
    }
}
