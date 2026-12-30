package app.organicmaps.wear.core

/**
 * The other ways of the planned route (wearable/other_ways.hpp) of a router of [RouterNative], and those of a map of
 * [WearMapNative]: WearRouterJni.cpp and WearMapJni.cpp.
 */
internal object OtherWaysNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** The kept route goes by the roads and may have them; a trail, a track and a way back have none. */
    @JvmStatic
    external fun nativeMayHave(router: Long): Boolean

    /** Looks for one more, as long as the route is built: false when there is none or by nativeCancel. */
    @JvmStatic
    external fun nativeFind(router: Long): Boolean

    /** Those found, see [app.organicmaps.wear.route.FoundWays]. */
    @JvmStatic
    external fun nativeFound(router: Long): ByteArray

    /** It becomes the kept route, and that one takes its place. */
    @JvmStatic
    external fun nativeChoose(router: Long, index: Int)

    /** The roads the kept route is another way than, for [RouterNative.nativeBuild]; empty for a usual one. */
    @JvmStatic
    external fun nativeKnownRoads(router: Long): String

    @JvmStatic
    external fun nativeClear(router: Long)

    /** Those of [nativeFound], pale under the route, with their labels; empty clears them. */
    @JvmStatic
    external fun nativeSetOnMap(map: Long, ways: ByteArray, labels: Array<String>)

    /**
     * What their labels keep clear of, as in [WearMapNative.nativeFreeArea]; told each time it changes while there are
     * any.
     */
    @JvmStatic
    external fun nativeSetControls(map: Long, controls: FloatArray, screen: FloatArray)

    /** The number of the one a tap at a point of the last frame means, by its label or its line; -1 for none. */
    @JvmStatic
    external fun nativeAt(map: Long, x: Float, y: Float, radiusPx: Float): Int
}
