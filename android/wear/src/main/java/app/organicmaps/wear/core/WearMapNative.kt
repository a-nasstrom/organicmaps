package app.organicmaps.wear.core

/**
 * The watch's own core (libs/wearable through android/wear/src/main/cpp). Not thread safe: a map is created and
 * called on one render thread. Buffers are little-endian; their layouts are described in WearMap.cpp.
 */
internal object WearMapNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** Measures labels for the core with the paint that draws them: width and height as float bits, packed. */
    fun interface TextMeasurer {
        fun measure(text: String, fontSize: Float): Long
    }

    /** Paths end with a slash. Resources are read from the APK, as on the phone. */
    @JvmStatic
    external fun nativeInitPlatform(apkPath: String, writableDir: String, tmpDir: String, language: String)

    @JvmStatic
    external fun nativeCreate(visualScale: Float, language: String): Long

    @JvmStatic
    external fun nativeDestroy(map: Long)

    @JvmStatic
    external fun nativeRegisterMaps(map: Long, dir: String): Int

    /** minLat, minLon, maxLat, maxLon of the country maps, empty when there are none. */
    @JvmStatic
    external fun nativeCountryMapsBounds(map: Long): DoubleArray

    @JvmStatic
    external fun nativeTileSizePx(map: Long): Int

    @JvmStatic
    external fun nativeSymbolsPng(map: Long): ByteArray

    // Plain values rather than an object: nothing to unpack on the native side of the call.
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativeVisibleTiles(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        widthPx: Int,
        heightPx: Int,
        headingDegrees: Double,
        centerOffsetPx: Float,
    ): FloatArray

    /** True when the style changed: its symbols then differ too. */
    @JvmStatic
    external fun nativeSetStyle(map: Long, outdoors: Boolean, dark: Boolean): Boolean

    @JvmStatic
    external fun nativeSetTrails(map: Long, hiking: Boolean, cycling: Boolean)

    @JvmStatic
    external fun nativeSetSubway(map: Long, visible: Boolean)

    @JvmStatic
    external fun nativeSetTerrain(map: Long, visible: Boolean)

    @JvmStatic
    external fun nativeRegisterTerrain(map: Long, dir: String): Int

    @JvmStatic
    external fun nativeSetLargeFont(map: Long, large: Boolean)

    @JvmStatic
    external fun nativeSet3dBuildings(map: Long, enabled: Boolean)

    @JvmStatic
    external fun nativeInvalidateTiles(map: Long)

    @JvmStatic
    external fun nativeSetTransliteration(enabled: Boolean)

    @JvmStatic
    external fun nativeSetImperialUnits(imperial: Boolean)

    /** Whether the sun is down there now, for the automatic dark style. */
    @JvmStatic
    external fun nativeIsNight(lat: Double, lon: Double): Boolean

    @JvmStatic
    external fun nativeRenderTile(map: Long, x: Int, y: Int, zoom: Int): ByteArray

    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePlaceOverlays(
        map: Long,
        lat: Double,
        lon: Double,
        zoom: Double,
        widthPx: Int,
        heightPx: Int,
        headingDegrees: Double,
        centerOffsetPx: Float,
        measurer: TextMeasurer,
    ): ByteArray

    /**
     * The sensors and the frames for what the app does (wearable::GetPowerPlan): location accuracy (0 off,
     * 1 coarse, 2 browse, 3 precise), meters between positions, background location (0 or 1), compass (0 or 1),
     * degrees of a turn before the compass reports it, the map drawn (0 or 1), the least seconds between frames.
     * `thermal` and `gpsMode` are wearable::Thermal and wearable::GpsMode.
     */
    @Suppress("LongParameterList")
    @JvmStatic
    external fun nativePowerPlan(
        isVisible: Boolean,
        isAlwaysOn: Boolean,
        isMapShown: Boolean,
        isActive: Boolean,
        isStationary: Boolean,
        isLowPower: Boolean,
        thermal: Int,
        gpsMode: Int,
    ): DoubleArray
}
