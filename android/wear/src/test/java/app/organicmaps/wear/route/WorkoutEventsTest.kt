package app.organicmaps.wear.route

import android.os.Looper
import app.organicmaps.wear.core.SessionNative
import app.organicmaps.wear.ui.PanelNotice
import java.time.Duration
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.ArgumentMatchers.anyDouble
import org.mockito.ArgumentMatchers.anyInt
import org.mockito.ArgumentMatchers.anyLong
import org.mockito.Mockito.mockStatic
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

// Instrumented, the core's bridge loads no library here.
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class WorkoutEventsTest {
    private val map = Any()
    private val cards = Any()

    @Test
    fun theCoreIsAskedAgainWhenTheMarkIsTold() {
        val told = told { it.onNotice(map, MARK) }
        assertEquals(listOf(MARK, MARK), told)
    }

    /** The wrist went down, or a screen covered the map: the time told ends there. */
    @Test
    fun aMarkIsNotToldUnseen() {
        val told =
            told {
                it.onNotice(map, MARK)
                it.onNoticeUnseen(map)
            }
        assertEquals(listOf(MARK, NONE), told)
    }

    /** The map is covered only after the cards over it have told. */
    @Test
    fun theScreenBeforeDoesNotEndTheNextOnesNotice() {
        val told =
            told {
                it.onNotice(map, NONE)
                it.onNotice(cards, MARK)
                it.onNoticeUnseen(map)
            }
        assertEquals(listOf(NONE, MARK, MARK), told)
    }

    // What the core was told until the mark's time was over.
    private fun told(tell: (WorkoutEvents) -> Unit): List<Int> = mockStatic(SessionNative::class.java).use { native ->
        val told = mutableListOf<Int>()
        native.`when`<DoubleArray> { SessionNative.nativeMarksToTell(HANDLE) }.thenReturn(doubleArrayOf(1.0, 0.0))
        native.`when`<Double> { SessionNative.nativeOnNotice(anyLong(), anyDouble(), anyInt()) }.thenAnswer {
            val notice = it.getArgument<Int>(2)
            told += notice
            // The second time the mark is told.
            if (notice == MARK && told.count { one -> one == MARK } == 1) SECONDS else Double.NaN
        }
        tell(WorkoutEvents({ HANDLE }, onTold = {}))
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(SECONDS.toLong() + 1))
        told
    }

    private companion object {
        const val HANDLE = 7L
        const val SECONDS = 4.0
        val MARK = PanelNotice.MARK.ordinal
        val NONE = PanelNotice.NONE.ordinal
    }
}
