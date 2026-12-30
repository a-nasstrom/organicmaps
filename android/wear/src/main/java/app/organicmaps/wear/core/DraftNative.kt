package app.organicmaps.wear.core

/**
 * A route by points before it is planned (wearable::RouteDraft): WearDraftJni.cpp, as MWMWatchRouteDraft on watchOS.
 * What a touch does and what the card tells is decided there. Points and routes are the bytes of RoutePoints.kt. Main
 * thread.
 */
@Suppress("TooManyFunctions")
internal object DraftNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** Of the first point, accepted; destroyed by [nativeDestroy]. */
    @JvmStatic
    external fun nativeCreate(start: ByteArray): Long

    @JvmStatic
    external fun nativeDestroy(draft: Long)

    /** After the card's button became another one under the finger, it does nothing this long. */
    @JvmStatic
    external fun nativeButtonGuardSeconds(): Double

    /** A tap this near to an accepted point, in dp, is on it. */
    @JvmStatic
    external fun nativeTapReachPoints(): Double

    /** At every position; false when nothing changes. */
    @JvmStatic
    external fun nativeSetUser(draft: Long, lat: Double, lon: Double): Boolean

    /** Whether a position is to come at all. */
    @JvmStatic
    external fun nativeSetCanLocate(draft: Long, canLocate: Boolean)

    /** The user's own choice: at them, or at the first point. */
    @JvmStatic
    external fun nativeSetStartsAtUser(draft: Long, startsAtUser: Boolean)

    /** On an accepted point within the radius, or the pin comes to the [target]. */
    @JvmStatic
    external fun nativeTap(draft: Long, lat: Double, lon: Double, radiusMeters: Double, target: ByteArray)

    /** The pin comes there. */
    @JvmStatic
    external fun nativePut(draft: Long, target: ByteArray)

    @JvmStatic
    external fun nativeAccept(draft: Long)

    /** The point chosen goes. */
    @JvmStatic
    external fun nativeRemove(draft: Long)

    @JvmStatic
    external fun nativeBack(draft: Long)

    @JvmStatic
    external fun nativeWaitForUser(draft: Long, isRound: Boolean)

    @JvmStatic
    external fun nativeStopWaiting(draft: Long)

    /** Once the position is there: 1 for a round route, 0 for another; -1 while none is to be made. */
    @JvmStatic
    external fun nativeTakeAwaited(draft: Long): Int

    @JvmStatic
    external fun nativeMakeRoute(draft: Long, isRound: Boolean, isFromFirstPoint: Boolean): ByteArray

    /** Back from the route planned of them. */
    @JvmStatic
    external fun nativeSetRoute(draft: Long, route: ByteArray)

    /** The count, then the points. */
    @JvmStatic
    external fun nativeRoute(draft: Long, isRound: Boolean): ByteArray

    /** All that is drawn and told of it now, see DraftState.read. */
    @JvmStatic
    external fun nativeState(draft: Long): ByteArray

    /** For [WearMapNative.nativeSetDraft]. */
    @JvmStatic
    external fun nativeLines(draft: Long): ByteArray

    /** All that is to be seen of it whole, latitude and longitude pairs. */
    @JvmStatic
    external fun nativeOutline(draft: Long): FloatArray

    /** The answer of the leg is still waited for. */
    @JvmStatic
    external fun nativeIsAwaited(draft: Long, leg: Int): Boolean

    /** Takes the [found] one ([RouterNative.nativeFindDraftLeg]) in any case; false for one not awaited any more. */
    @JvmStatic
    external fun nativeSetLeg(draft: Long, leg: Int, found: Long): Boolean

    /** Of one found for a draft that is gone. */
    @JvmStatic
    external fun nativeDropLeg(found: Long)

    /** For another way of travel, or other maps. */
    @JvmStatic
    external fun nativeForgetLegs(draft: Long)
}
