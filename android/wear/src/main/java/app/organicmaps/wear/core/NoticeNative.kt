package app.organicmaps.wear.core

/** What is told on the way and when, by a card or a tap: the core's rules (wearable::screen). */
internal object NoticeNative {
    init {
        System.loadLibrary("organicmaps_wear")
    }

    /** A notice of passing may take the panel's place: the next turn is far, or none (a negative distance). */
    @JvmStatic
    external fun nativeMayNoticeOverTurn(metersToTurn: Double): Boolean

    /** A notice of passing (a place ahead, the sunset) may be told now (wearable::screen::MayTellPassing). */
    @JvmStatic
    external fun nativeMayTellPassing(
        metersToTurn: Double,
        isTurnPanelDue: Boolean,
        isTapped: Boolean,
        isNoticeShown: Boolean,
        isRouteLost: Boolean,
    ): Boolean

    /** Seconds a tap waits for the one that plays (wearable::screen::GetTapDelay); the ranks as TapRank. */
    @JvmStatic
    external fun nativeTapDelay(asked: Int, playing: Int, playingSecondsLeft: Double): Double
}
