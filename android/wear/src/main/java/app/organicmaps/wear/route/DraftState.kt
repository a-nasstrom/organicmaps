package app.organicmaps.wear.route

import app.organicmaps.wear.map.string
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** What the cross of a route by points does, one step at a time (wearable::RouteDraft::Cross). */
internal enum class DraftCross { BACK, ASK, END }

/** RouteDraft::Card::Title: "Point B", or the length. */
internal enum class DraftTitle { POINT, LENGTH }

/** RouteDraft::Card::Details: "Tap the map", the text as it is, no way, or the map of the id in the text is missing. */
internal enum class DraftDetails { TAP_MAP, TEXT, NO_WAY, NO_MAP }

/** RouteDraft::Card::Button. */
internal enum class DraftButton { SEARCH, ACCEPT, BUILD, REMOVE, OF_START, FROM_FIRST_POINT, BUILD_FROM_FIRST_POINT }

/** Where the route could start instead (RouteDraft::Card::OtherStart). */
internal enum class DraftOtherStart { NONE, USER, FIRST_POINT }

/** All that is drawn and told of a route by points now (wearable::RouteDraft). */
internal data class DraftState(
    val canPut: Boolean,
    val isEmpty: Boolean,
    val startsAtUser: Boolean,
    /** The route is to start at the user, whose position is not known: asked first. */
    val asksForStart: Boolean,
    val isWaiting: Boolean,
    val isRoundAwaited: Boolean,
    val cross: DraftCross,
    val card: Card,
    /** Without the pin. */
    val marks: List<Mark>,
    val pin: Mark?,
    val leg: Leg?,
) {
    /** wearable::RouteDraft::Card. */
    data class Card(
        val title: DraftTitle,
        val details: DraftDetails,
        val button: DraftButton,
        /** Of the button; of "back here" of the first point's dial. */
        val isEnabled: Boolean = true,
        val otherStart: DraftOtherStart = DraftOtherStart.NONE,
        val canGoBack: Boolean = false,
        /** Before the text: "From me". */
        val isFromUser: Boolean = false,
        /** In its place: the position is waited for. */
        val isLocating: Boolean = false,
        val letter: String = "",
        val length: String = "",
        val text: String = "",
    )

    data class Mark(val lat: Double, val lon: Double, val letter: String, val isChosen: Boolean)

    /** To be looked for by the router. */
    data class Leg(val id: Int, val from: Pair<Double, Double>, val to: Pair<Double, Double>)

    companion object {
        /** The layout of DraftNative.nativeState. */
        fun read(bytes: ByteArray): DraftState {
            val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            return DraftState(
                canPut = buffer.flag(),
                isEmpty = buffer.flag(),
                startsAtUser = buffer.flag(),
                asksForStart = buffer.flag(),
                isWaiting = buffer.flag(),
                isRoundAwaited = buffer.flag(),
                cross = buffer.entry(DraftCross.entries),
                card = buffer.card(),
                marks = List(buffer.int) { buffer.readMark() },
                pin = if (buffer.flag()) buffer.readMark() else null,
                leg = if (buffer.flag()) Leg(buffer.int, buffer.place(), buffer.place()) else null,
            )
        }

        private fun ByteBuffer.card() = Card(
            title = entry(DraftTitle.entries),
            details = entry(DraftDetails.entries),
            button = entry(DraftButton.entries),
            isEnabled = flag(),
            otherStart = entry(DraftOtherStart.entries),
            canGoBack = flag(),
            isFromUser = flag(),
            isLocating = flag(),
            letter = string(),
            length = string(),
            text = string(),
        )

        private fun ByteBuffer.readMark() = Mark(double, double, string(), flag())

        private fun ByteBuffer.place() = double to double

        private fun <T> ByteBuffer.entry(entries: List<T>) = entries[get().toInt()]
    }
}
