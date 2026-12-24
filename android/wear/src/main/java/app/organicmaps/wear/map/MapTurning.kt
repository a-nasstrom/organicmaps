package app.organicmaps.wear.map

import app.organicmaps.wear.core.WearMapNative

/** Whether the map turns with the user and where to, by the core's rules (wearable::GetMapTurn, wearable::TurnMap). */
internal class MapTurning {
    // Outside navigation the map turns with the user, by the button's second tap: along the compass, on a recording
    // along the way.
    private var isHeadingUp = false

    // Navigating with the map north up, as asked by the position button; until the next navigation.
    private var isNorthUpNavigating = false

    /** The map turns along the compass or the way while following the position: the position button shows north. */
    var isTurned = false
        private set

    /** Where the map turns to, degrees clockwise. */
    var heading = 0.0
        private set

    /** The position button's tap: with the user or back north up. */
    fun toggle(outing: MapOuting) {
        if (outing.isGuided) isNorthUpNavigating = !isNorthUpNavigating else isHeadingUp = !isHeadingUp
    }

    /** The user moved the map. */
    fun endHeadingUp() {
        isHeadingUp = false
    }

    /** A navigation begins or ends: each begins turned along the way. */
    fun startNavigating() {
        isNorthUpNavigating = false
    }

    /** No more asked to turn where nothing turns the map: the compass off, without an outing. */
    fun dropWithoutDirection(outing: MapOuting, usesCompass: Boolean) {
        if (!outing.mayTurnMap(usesCompass)) isHeadingUp = false
    }

    /** Where the compass turned the map it does not stay: along the way, or north up until the first course. */
    fun forgetCompass() {
        heading = 0.0
        isTurned = false
    }

    /**
     * North up or with the user, a navigation unless asked otherwise, else as asked: on an outing the way the user
     * goes, held while standing, without one along the compass. [onTurned] before the map begins to turn or ends.
     */
    fun update(outing: MapOuting, wayCourse: Double, look: Double, force: Boolean, onTurned: () -> Unit) {
        val turnsWithUser = if (outing.isGuided) !isNorthUpNavigating else isHeadingUp
        val turn = WearMapNative.nativeMapTurn(outing.isOuting, turnsWithUser)
        heading = WearMapNative.nativeTurnMap(turn, heading, wayCourse, look, force)
        val turnsNow = WearMapNative.nativeIsMapTurned(turn, isTurned, wayCourse, look)
        if (turnsNow == isTurned) return
        onTurned()
        isTurned = turnsNow
    }
}
