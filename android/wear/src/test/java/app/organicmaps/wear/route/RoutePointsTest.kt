package app.organicmaps.wear.route

import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** The layouts of WearDraftJni.cpp, which its own tests write and read too (wear_bridge_tests.cpp). */
class RoutePointsTest {
    private fun buffer(fill: ByteBuffer.() -> Unit): ByteArray {
        val buffer = ByteBuffer.allocate(BUFFER_SIZE).order(ByteOrder.LITTLE_ENDIAN).apply(fill)
        return buffer.array().copyOf(buffer.position())
    }

    private fun ByteBuffer.flags(vararg values: Int) = values.forEach { put(it.toByte()) }

    private fun ByteBuffer.text(value: String) = value.toByteArray().let { putInt(it.size).put(it) }

    private fun ByteBuffer.point(lat: Double, lon: Double, name: String) = putDouble(lat).putDouble(lon).text(name)

    @Test
    fun aRouteIsWrittenAsTheCoreReadsIt() {
        val route =
            RoutePoints(
                start = null,
                stops = listOf(Navigator.Point("Лендхафен", 46.63, 14.31), Navigator.Point("", 46.64, 14.32)),
                finish = Navigator.Point("Kreuzbergl", 46.65, 14.33),
            )
        val bytes =
            buffer {
                flags(0)
                putInt(2)
                point(46.63, 14.31, "Лендхафен")
                point(46.64, 14.32, "")
                flags(1)
                point(46.65, 14.33, "Kreuzbergl")
            }
        assertArrayEquals(bytes, route.bytes())
        val read = RoutePoints.read(bytes)
        assertNull(read.start)
        assertEquals(listOf("Лендхафен", ""), read.stops.map { it.name })
        assertEquals(46.64 to 14.32, read.stops[1].lat to read.stops[1].lon)
        assertEquals("Kreuzbergl", read.finish?.name)
        // Without the finish, still to be chosen.
        val open = RoutePoints(route.finish, emptyList(), null)
        assertNull(RoutePoints.read(open.bytes()).finish)
        assertEquals("Kreuzbergl", RoutePoints.read(open.bytes()).start?.name)
    }

    @Test
    fun theRowsOfAnEnd() {
        val rows =
            EndRow.readAll(
                buffer {
                    putInt(2)
                    flags(0, 1)
                    text("")
                    text("")
                    flags(1, 0)
                    text("Kreuzbergl")
                    text("A")
                },
            )
        assertEquals(EndRow(EndChoice.MY_LOCATION, isInUse = true, "", ""), rows[0])
        assertEquals(EndRow(EndChoice.OTHER_END, isInUse = false, "Kreuzbergl", "A"), rows[1])
    }

    @Test
    fun allOfADraft() {
        val state =
            DraftState.read(
                buffer {
                    // Whether a point can be put, it is empty, it starts at the user, it asks, it waits, a round one.
                    flags(1, 0, 1, 0, 1, 1)
                    flags(DraftCross.ASK.ordinal)
                    flags(DraftTitle.LENGTH.ordinal, DraftDetails.TEXT.ordinal, DraftButton.OF_START.ordinal)
                    flags(0, DraftOtherStart.FIRST_POINT.ordinal, 1, 0, 1)
                    text("B")
                    text("≈ 1,2 km")
                    text("A–B")
                    putInt(1)
                    putDouble(46.63).putDouble(14.31).text("A")
                    flags(1)
                    flags(1)
                    putDouble(46.64).putDouble(14.32).text("B")
                    flags(0)
                    flags(1)
                    putInt(7).putDouble(46.63).putDouble(14.31).putDouble(46.64).putDouble(14.32)
                },
            )
        assertEquals(
            DraftState(
                canPut = true,
                isEmpty = false,
                startsAtUser = true,
                asksForStart = false,
                isWaiting = true,
                isRoundAwaited = true,
                cross = DraftCross.ASK,
                card =
                    DraftState.Card(
                        DraftTitle.LENGTH,
                        DraftDetails.TEXT,
                        DraftButton.OF_START,
                        isEnabled = false,
                        DraftOtherStart.FIRST_POINT,
                        canGoBack = true,
                        isFromUser = false,
                        isLocating = true,
                        letter = "B",
                        length = "≈ 1,2 km",
                        text = "A–B",
                    ),
                marks = listOf(DraftState.Mark(46.63, 14.31, "A", isChosen = true)),
                pin = DraftState.Mark(46.64, 14.32, "B", isChosen = false),
                leg = DraftState.Leg(7, 46.63 to 14.31, 46.64 to 14.32),
            ),
            state,
        )
    }

    private companion object {
        const val BUFFER_SIZE = 512
    }
}
