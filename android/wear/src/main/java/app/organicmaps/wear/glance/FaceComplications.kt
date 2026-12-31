package app.organicmaps.wear.glance

import android.app.PendingIntent
import android.content.Context
import android.graphics.drawable.Icon
import androidx.wear.watchface.complications.data.ComplicationData
import androidx.wear.watchface.complications.data.ComplicationText
import androidx.wear.watchface.complications.data.ComplicationType
import androidx.wear.watchface.complications.data.LongTextComplicationData
import androidx.wear.watchface.complications.data.MonochromaticImage
import androidx.wear.watchface.complications.data.MonochromaticImageComplicationData
import androidx.wear.watchface.complications.data.PlainComplicationText
import androidx.wear.watchface.complications.data.RangedValueComplicationData
import androidx.wear.watchface.complications.data.ShortTextComplicationData
import androidx.wear.watchface.complications.datasource.ComplicationDataTimeline
import androidx.wear.watchface.complications.datasource.ComplicationRequest
import androidx.wear.watchface.complications.datasource.SuspendingComplicationDataSourceService
import androidx.wear.watchface.complications.datasource.SuspendingTimelineComplicationDataSourceService
import androidx.wear.watchface.complications.datasource.TimeInterval
import androidx.wear.watchface.complications.datasource.TimelineEntry
import app.organicmaps.wear.AppSession
import app.organicmaps.wear.Entry
import app.organicmaps.wear.R
import app.organicmaps.wear.route.FaceContent
import java.time.Instant
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/** The map on the watch face: with a route its arrival, in a ring of the way done. A tap opens the map. */
class MapComplicationService : SuspendingTimelineComplicationDataSourceService() {
    override fun getPreviewData(type: ComplicationType): ComplicationData? {
        val finish = getString(R.string.watch_finish)
        val arrival = "15:50"
        return data(type, FaceTexts(R.drawable.ic_route_finish, arrival, finish, arrival, finish, PREVIEW_DONE))
    }

    override suspend fun onComplicationRequest(request: ComplicationRequest): ComplicationDataTimeline? =
        withContext(Dispatchers.Main) {
            val now = System.currentTimeMillis()
            val content = AppSession.current?.glances?.face?.asked() ?: FaceContent.Rest

            fun told(content: FaceContent) =
                data(request.complicationType, FaceTexts.of(content, this@MapComplicationService, now))
            val rest = told(FaceContent.Rest) ?: return@withContext null
            // Left on the face by an app the system killed, the outing goes by itself.
            val validity = Instant.ofEpochMilli(now).let { TimeInterval(it, it.plusMillis(GlanceUpdates.VALID_MS)) }
            val outing = content.takeIf { it != FaceContent.Rest }?.let(::told)
            ComplicationDataTimeline(rest, listOfNotNull(outing?.let { TimelineEntry(validity, it) }))
        }

    private fun data(type: ComplicationType, texts: FaceTexts) = complication(this, type, texts, Entry.MAP)

    private companion object {
        const val PREVIEW_DONE = 0.6
    }
}

/** Starts a recording of the kind chosen last from the watch face, with the countdown. */
class RecordComplicationService : SuspendingComplicationDataSourceService() {
    override fun getPreviewData(type: ComplicationType): ComplicationData? = data(type)

    override suspend fun onComplicationRequest(request: ComplicationRequest): ComplicationData? =
        data(request.complicationType)

    private fun data(type: ComplicationType): ComplicationData? {
        val name = getString(R.string.start_track_recording)
        val texts =
            FaceTexts(R.drawable.ic_record, "", null, name, name, words = listOf(getString(R.string.watch_menu_start)))
        return complication(this, type, texts, Entry.RECORD)
    }
}

/** Null for a type neither has in the manifest. */
private fun complication(context: Context, type: ComplicationType, texts: FaceTexts, tap: Entry): ComplicationData? {
    val description = text(texts.description)
    val image = MonochromaticImage.Builder(Icon.createWithResource(context, texts.icon)).build()
    val action =
        PendingIntent.getActivity(
            context,
            // The extras alone do not tell two of them apart.
            tap.ordinal,
            tap.intent(context),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
    return when (type) {
        ComplicationType.MONOCHROMATIC_IMAGE ->
            MonochromaticImageComplicationData.Builder(image, description).setTapAction(action).build()

        ComplicationType.SHORT_TEXT ->
            ShortTextComplicationData
                .Builder(text(texts.shortOrWord), description)
                .setMonochromaticImage(image)
                .setTapAction(action)
                .build()

        ComplicationType.RANGED_VALUE ->
            RangedValueComplicationData
                .Builder(texts.done.toFloat(), 0f, 1f, description)
                .setMonochromaticImage(image)
                .apply { if (texts.short.isNotEmpty()) setText(text(texts.short)) }
                .setTapAction(action)
                .build()

        ComplicationType.LONG_TEXT ->
            LongTextComplicationData
                .Builder(text(texts.text), description)
                .setTitle(texts.title?.let(::text))
                .setMonochromaticImage(image)
                .setTapAction(action)
                .build()

        else -> null
    }
}

private fun text(text: String): ComplicationText = PlainComplicationText.Builder(text).build()
