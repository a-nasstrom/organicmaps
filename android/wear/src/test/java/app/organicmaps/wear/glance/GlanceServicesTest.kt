package app.organicmaps.wear.glance

import android.app.PendingIntent
import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager
import androidx.test.core.app.ApplicationProvider
import androidx.wear.protolayout.DeviceParametersBuilders.DeviceParameters
import androidx.wear.protolayout.DeviceParametersBuilders.SCREEN_SHAPE_ROUND
import androidx.wear.protolayout.ProtoLayoutScope
import androidx.wear.protolayout.TimelineBuilders.Timeline
import androidx.wear.protolayout.material3.materialScopeWithResources
import androidx.wear.watchface.complications.data.ComplicationType
import app.organicmaps.wear.Entry
import app.organicmaps.wear.core.RouterNative
import app.organicmaps.wear.route.FaceContent
import app.organicmaps.wear.route.RouteType
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.mockito.Mockito.mockStatic
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/** What the services of the watch face and the tile give the system, and where a tap leads. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], instrumentedPackages = ["app.organicmaps.wear.core"])
class GlanceServicesTest {
    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val now = 1_798_000_000_000L
    private val tile = Robolectric.buildService(OutingTileService::class.java).get()

    // The names the system knows in a manifest are not all those of the library.
    private val types = mapOf(
        "RANGED_VALUE" to ComplicationType.RANGED_VALUE,
        "SHORT_TEXT" to ComplicationType.SHORT_TEXT,
        "LONG_TEXT" to ComplicationType.LONG_TEXT,
        "ICON" to ComplicationType.MONOCHROMATIC_IMAGE,
    )

    private fun declaredTypes(service: Class<*>) = context.packageManager
        .getServiceInfo(ComponentName(context, service), PackageManager.GET_META_DATA)
        .metaData
        .getString("android.support.wearable.complications.SUPPORTED_TYPES")!!
        .split(",")
        .map(types::getValue)

    private fun entry(tap: PendingIntent?) = Entry.of(shadowOf(tap).savedIntent)

    @Test
    fun eachDeclaredFormOpensItsOwn() {
        val map = Robolectric.buildService(MapComplicationService::class.java).get()
        for (type in declaredTypes(MapComplicationService::class.java)) {
            val data = map.getPreviewData(type)
            assertEquals(type, data?.type)
            assertEquals(Entry.MAP, entry(data?.tapAction))
        }
        val record = Robolectric.buildService(RecordComplicationService::class.java).get()
        for (type in declaredTypes(RecordComplicationService::class.java)) {
            val data = record.getPreviewData(type)
            assertEquals(type, data?.type)
            assertEquals(Entry.RECORD, entry(data?.tapAction))
        }
    }

    private fun timeline(content: FaceContent): Timeline {
        val device =
            DeviceParameters
                .Builder()
                .setScreenWidthDp(192)
                .setScreenHeightDp(192)
                .setScreenDensity(2f)
                .setScreenShape(SCREEN_SHAPE_ROUND)
                .build()
        var timeline: Timeline? = null
        mockStatic(RouterNative::class.java) { 0 }.use {
            materialScopeWithResources(context, ProtoLayoutScope(), device) {
                with(tile) { timeline(content, now) }.also { timeline = it }.timelineEntries[0].layout!!.root!!
            }
        }
        return timeline!!
    }

    private fun Timeline.text(entry: Int) = timelineEntries[entry].layout!!.toByteArray().toString(Charsets.UTF_8)

    @Test
    fun threeButtonsAtRest() {
        val timeline = timeline(FaceContent.Rest)
        assertEquals(1, timeline.timelineEntries.size)
        for (entry in listOf(Entry.WALK, Entry.RIDE, Entry.MAP)) {
            assertTrue(entry.name, entry.name in timeline.text(0))
        }
    }

    @Test
    fun anOutingOpensTheAppAndGoesByItself() {
        val route = FaceContent.Route("Kreuzbergl", now, 0.4, isPaused = true)
        for (content in listOf(FaceContent.Recording(RouteType.BICYCLE), route)) {
            val timeline = timeline(content)
            assertEquals(2, timeline.timelineEntries.size)
            // Under it what is at rest, for good.
            assertNull(timeline.timelineEntries[0].validity)
            assertTrue(Entry.WALK.name in timeline.text(0))
            val validity = timeline.timelineEntries[1].validity
            assertNotNull(validity)
            assertEquals(now..now + GlanceUpdates.VALID_MS, validity!!.startMillis..validity.endMillis)
            assertTrue(Entry.MAP.name in timeline.text(1))
            assertTrue(Entry.WALK.name !in timeline.text(1) && Entry.RIDE.name !in timeline.text(1))
        }
    }
}
