package app.organicmaps.wear.ui

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import app.organicmaps.wear.route.LoopRequest
import app.organicmaps.wear.route.LoopSettings
import app.organicmaps.wear.route.loopEnds

/** Looks for round trips as wished, from the start chosen or from the user, once their position is known. */
internal class LoopSearch(private val state: AppState, private val settings: () -> LoopSettings) {
    constructor(state: AppState, context: Context) : this(state, { LoopSettings.load(context) })

    /** It begins with the first position. */
    var isWaitingForUser by mutableStateOf(false)
        private set

    /** Neither a start chosen nor a position. */
    var isAskingForStart by mutableStateOf(false)

    val isOn: Boolean get() = isWaitingForUser || state.trails.loopProgress != null

    fun find() {
        isWaitingForUser = false
        val ends = state.navigator.loopEnds
        val start = ends.start?.let { it.lat to it.lon } ?: state.model.myPosition()
        if (start == null) {
            isAskingForStart = true
            return
        }
        val asked = settings()
        val meters = asked.length * if (state.settings.imperialUnits) MILE_M else KILOMETER_M
        state.trails.findLoops(
            LoopRequest(
                asked.type,
                start.first,
                start.second,
                meters,
                asked.climb,
                asked.surface,
                asked.side,
                ends,
            ),
        )
    }

    fun waitForUser() {
        isAskingForStart = false
        if (state.locationLack != null) return state.needLocation(::waitForUser)
        isWaitingForUser = true
        // It came during the question.
        userMoved()
    }

    fun userMoved() {
        if (isWaitingForUser && state.model.myPosition() != null) find()
    }

    fun stop() {
        isWaitingForUser = false
        state.trails.cancelLoops()
    }

    private companion object {
        const val MILE_M = 1609.344
        const val KILOMETER_M = 1000.0
    }
}
