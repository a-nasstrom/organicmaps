package app.organicmaps.wear.map

import app.organicmaps.wear.core.GlideNative

/**
 * The position, the map's turn and the mark on their way to the latest ones, and which of their steps are drawn: once
 * something moves by what can be seen since the last picture. A step of a trembling wrist mostly moves the arrow by a
 * small part of a pixel.
 */
internal class Glide(
    private val position: ShownPosition,
    private val turning: MapTurning,
    private val marker: PositionMarker,
    private val heading: PositionHeading,
    private val screen: () -> GlideScreen,
) {
    private var drawn: GlidePicture? = null

    // Of the pause: what comes after it goes on from there.
    private var aim: GlideAim? = null

    fun onDrawn(picture: GlidePicture) {
        drawn = picture
    }

    fun isSeen(next: GlidePicture): Boolean {
        val drawn = drawn ?: return true
        return GlideNative.nativeIsShiftSeen(drawn.values, next.values, screen().values)
    }

    /** The seconds without a step, beyond the next frame, after the one to the [next] picture now. */
    fun pause(next: GlidePicture, aim: GlideAim): Double {
        val drawn = drawn ?: return 0.0
        this.aim = aim
        return marker.pause(drawn, next, heading, aim, screen())
    }

    /** One step, the mark aimed on the way; true once all are at the latest ones. */
    fun step(target: Pair<Double, Double>?, seconds: Double, aimMark: () -> Boolean): Boolean {
        val isThere = stepMap(target, seconds)
        aimMark()
        return marker.step(seconds) && isThere && heading.isSettled
    }

    private fun stepMap(target: Pair<Double, Double>?, seconds: Double): Boolean {
        val isThere = position.step(target, seconds)
        return turning.step(seconds) && isThere
    }

    /** As with a step at each frame of a pause, between these seconds ago: none of them would have been seen. */
    fun pass(from: Double, to: Double, target: Pair<Double, Double>?) {
        val aim = aim ?: return
        stepMap(target, from - to)
        marker.stepAgo(from, to, heading, aim)
    }
}
