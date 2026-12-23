package app.organicmaps.wear.map

import android.graphics.Matrix
import app.organicmaps.wear.core.WearMapNative
import kotlin.math.max

/**
 * The map leaned back around the level line through the followed position (wearable::Tilt): the core's matrix and its
 * inverse, row by row, for pixels from the position's place on the screen.
 */
internal class MapTilt(val degrees: Double, private val matrix: DoubleArray, private val inverse: DoubleArray) {
    val isFlat: Boolean get() = degrees == 0.0

    /** For the canvas; none is needed when flat. */
    val canvasMatrix: Matrix by lazy {
        Matrix().apply { setValues(FloatArray(matrix.size) { this@MapTilt.matrix[it].toFloat() }) }
    }

    /** From the flat map to the screen; what is beside the camera or behind it goes far below, as in the core. */
    fun project(x: Double, y: Double): Pair<Double, Double> = apply(matrix, x, y, MIN_DEPTH)

    fun unproject(x: Double, y: Double): Pair<Double, Double> = apply(inverse, x, y, 0.0)

    private fun apply(m: DoubleArray, x: Double, y: Double, minDepth: Double): Pair<Double, Double> {
        if (isFlat) return x to y
        val w = max(m[W] * x + m[W + 1] * y + m[W + 2], minDepth)
        return (m[0] * x + m[1] * y + m[2]) / w to (m[Y] * x + m[Y + 1] * y + m[Y + 2]) / w
    }

    override fun equals(other: Any?): Boolean = other is MapTilt && matrix.contentEquals(other.matrix)

    override fun hashCode(): Int = matrix.contentHashCode()

    companion object {
        // The matrix's rows.
        private const val Y = 3
        private const val W = 6

        // The core's kMinDepth.
        private const val MIN_DEPTH = 0.1
        private val IDENTITY = doubleArrayOf(1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0)

        val FLAT = MapTilt(0.0, IDENTITY, IDENTITY)

        fun of(degrees: Double, screenHeightPx: Int): MapTilt {
            if (degrees <= 0) return FLAT
            val values = WearMapNative.nativeTiltMatrices(degrees, screenHeightPx)
            return MapTilt(
                degrees,
                values.copyOfRange(0, IDENTITY.size),
                values.copyOfRange(IDENTITY.size, values.size),
            )
        }
    }
}

/** The map's tilt on its way to the core's angle (wearable::GetTiltDegrees, StepTilt). */
internal class TiltGlide(private val isRoundScreen: Boolean) {
    /** Shown now. */
    var degrees = 0.0
        private set
    private var target = 0.0
    private var heightPx = 0
    private var tilt = MapTilt.FLAT

    /** Goes to the core's angle, or is there at once; whether it has a way to go. */
    fun aim(
        isFollowedOuting: Boolean,
        isBicycle: Boolean,
        zoom: Double,
        settings: MapSettings,
        isSmooth: Boolean,
    ): Boolean {
        val setting = settings.tiltDegrees.toDouble()
        target = WearMapNative.nativeTiltDegrees(isFollowedOuting, isFollowedOuting, isBicycle, zoom, setting)
        if (!isSmooth) degrees = target
        return degrees != target
    }

    /** True once it is there. */
    fun step(seconds: Double): Boolean {
        degrees = WearMapNative.nativeStepTilt(degrees, target, seconds)
        return degrees == target
    }

    /** The followed position's place, lower as the map leans back (wearable::GetTiltedAnchor). */
    fun anchor(
        widthPx: Int,
        heightPx: Int,
        panelWidth: Double,
        isNavigating: Boolean,
        isTurned: Boolean,
    ): DoubleArray = WearMapNative.nativeFollowedAnchor(
        widthPx,
        heightPx,
        isRoundScreen,
        panelWidth,
        isNavigating,
        isTurned,
        degrees,
    )

    fun on(screenHeightPx: Int): MapTilt {
        if (tilt.degrees != degrees || heightPx != screenHeightPx) {
            tilt = MapTilt.of(degrees, screenHeightPx)
            heightPx = screenHeightPx
        }
        return tilt
    }
}
