package app.organicmaps.wear.map

import android.graphics.Matrix
import app.organicmaps.wear.core.WearMapNative

/**
 * What a frame of the map was composed for (wearable::Frame): a flat picture of the ground, bigger than the screen,
 * that is then moved, turned, scaled and tilted to the camera as it goes on.
 */
internal class FrameShape private constructor(
    /** The camera on the picture itself: never tilted, its center out of the middle as the tilt asks. */
    val ground: MapCamera,
    val width: Int,
    val height: Int,
    private val screen: Pair<Int, Int>,
    private val tilt: MapTilt,
    private val margin: Int,
) {
    /** The frame's pixels of a point of the map. */
    fun toFrame(lat: Double, lon: Double, tileSizePx: Int): FloatArray =
        ground.toScreen(lat, lon, width, height, tileSizePx)

    /** Turned, scaled or tilted otherwise the frame is blurred, and its labels may come over each other. */
    fun isSameView(camera: MapCamera): Boolean =
        ground.heading == camera.heading && ground.zoom == camera.zoom && tilt == camera.tilt

    /** Composed for the same screen and zoom, it still fills the screen with half of its margin to spare. */
    fun isEnough(camera: MapCamera, widthPx: Int, heightPx: Int, tileSizePx: Int): Boolean {
        if (screen != widthPx to heightPx || ground.zoom != camera.zoom) return false
        val spare = margin / 2f
        val w = widthPx.toFloat()
        val h = heightPx.toFloat()
        val corners = arrayOf(0f to 0f, w to 0f, 0f to h, w to h)
        return corners.all { (x, y) ->
            val point = camera.fromScreen(x, y, widthPx, heightPx, tileSizePx)
            val inFrame = toFrame(point[0], point[1], tileSizePx)
            inFrame[0] in spare..width - spare && inFrame[1] in spare..height - spare
        }
    }

    /** How the frame is turned on the screen, degrees clockwise. */
    fun turn(camera: MapCamera): Float = MapCamera.angleDifference(camera.heading, ground.heading).toFloat()

    /** The frame where the camera shows its center now. */
    fun toScreen(matrix: Matrix, camera: MapCamera, widthPx: Int, heightPx: Int, tileSizePx: Int) {
        val ks = MapCamera.pxPerUnit(tileSizePx, camera.zoom)
        val scale = (ks / MapCamera.pxPerUnit(tileSizePx, ground.zoom)).toFloat()
        matrix.reset()
        matrix.preTranslate(widthPx / 2f + camera.centerOffsetXPx, heightPx / 2f + camera.centerOffsetYPx)
        // Leaned back as a whole: the tiles, the lines and what lies on them.
        if (!camera.tilt.isFlat) matrix.preConcat(camera.tilt.canvasMatrix)
        matrix.preRotate(-camera.heading.toFloat())
        matrix.preTranslate(
            ((ground.lon - camera.lon) * ks).toFloat(),
            ((MapCamera.latToY(camera.lat) - MapCamera.latToY(ground.lat)) * ks).toFloat(),
        )
        matrix.preScale(scale, scale)
        matrix.preRotate(ground.heading.toFloat())
        matrix.preTranslate(-(width / 2f + ground.centerOffsetXPx), -(height / 2f + ground.centerOffsetYPx))
    }

    companion object {
        fun of(camera: MapCamera, widthPx: Int, heightPx: Int, margin: Int): FrameShape {
            val frame =
                WearMapNative.nativeFrame(
                    widthPx,
                    heightPx,
                    camera.centerOffsetXPx,
                    camera.centerOffsetYPx,
                    camera.tilt.degrees,
                    margin,
                )
            return FrameShape(
                camera.copy(
                    centerOffsetXPx = frame[OFFSET_X],
                    centerOffsetYPx = frame[OFFSET_X + 1],
                    tilt = MapTilt.FLAT,
                ),
                frame[0].toInt(),
                frame[1].toInt(),
                widthPx to heightPx,
                camera.tilt,
                margin,
            )
        }

        // nativeFrame: the width, the height, then the center's offset.
        private const val OFFSET_X = 2
    }
}
