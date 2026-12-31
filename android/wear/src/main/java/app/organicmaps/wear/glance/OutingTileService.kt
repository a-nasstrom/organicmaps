package app.organicmaps.wear.glance

import android.content.ComponentName
import androidx.wear.protolayout.ActionBuilders.launchAction
import androidx.wear.protolayout.ActionBuilders.stringExtra
import androidx.wear.protolayout.DimensionBuilders.expand
import androidx.wear.protolayout.LayoutElementBuilders.Layout
import androidx.wear.protolayout.LayoutElementBuilders.LayoutElement
import androidx.wear.protolayout.ModifiersBuilders.Clickable
import androidx.wear.protolayout.TimelineBuilders.TimeInterval
import androidx.wear.protolayout.TimelineBuilders.Timeline
import androidx.wear.protolayout.TimelineBuilders.TimelineEntry
import androidx.wear.protolayout.layout.androidImageResource
import androidx.wear.protolayout.layout.imageResource
import androidx.wear.protolayout.material3.ButtonColors
import androidx.wear.protolayout.material3.CardColors
import androidx.wear.protolayout.material3.GraphicDataCardDefaults.constructGraphic
import androidx.wear.protolayout.material3.MaterialScope
import androidx.wear.protolayout.material3.ProgressIndicatorColors
import androidx.wear.protolayout.material3.Typography
import androidx.wear.protolayout.material3.buttonGroup
import androidx.wear.protolayout.material3.circularProgressIndicator
import androidx.wear.protolayout.material3.graphicDataCard
import androidx.wear.protolayout.material3.icon
import androidx.wear.protolayout.material3.iconButton
import androidx.wear.protolayout.material3.iconEdgeButton
import androidx.wear.protolayout.material3.primaryLayout
import androidx.wear.protolayout.material3.text
import androidx.wear.protolayout.modifiers.LayoutModifier
import androidx.wear.protolayout.modifiers.clickable
import androidx.wear.protolayout.modifiers.contentDescription
import androidx.wear.protolayout.types.argb
import androidx.wear.protolayout.types.layoutString
import androidx.wear.tiles.Material3TileService
import androidx.wear.tiles.RequestBuilders.TileRequest
import androidx.wear.tiles.TileBuilders.Tile
import app.organicmaps.wear.AppSession
import app.organicmaps.wear.Entry
import app.organicmaps.wear.MapActivity
import app.organicmaps.wear.R
import app.organicmaps.wear.route.FaceContent
import app.organicmaps.wear.route.WorkoutKind
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * At rest the buttons that start a recording, with the countdown, and one of the map; during an outing what the wide
 * complication tells. Its look is one, dark, whatever the map's: the core that knows the looks is not loaded for it.
 */
class OutingTileService : Material3TileService(allowDynamicTheme = false) {
    override suspend fun MaterialScope.tileResponse(requestParams: TileRequest): Tile {
        val content = withContext(Dispatchers.Main) { AppSession.current?.glances?.tile?.asked() } ?: FaceContent.Rest
        return Tile
            .Builder()
            // The images come to the system only with a version, though the library adds its own to it.
            .setResourcesVersion("1")
            .setTileTimeline(timeline(content, System.currentTimeMillis()))
            .build()
    }

    internal fun MaterialScope.timeline(content: FaceContent, nowMillis: Long): Timeline {
        val timeline = Timeline.Builder().addTimelineEntry(entry(rest()).build())
        if (content != FaceContent.Rest) {
            // Left by an app the system killed, the outing goes by itself.
            val end = nowMillis + GlanceUpdates.VALID_MS
            val validity = TimeInterval.Builder().setStartMillis(nowMillis).setEndMillis(end).build()
            val texts = FaceTexts.of(content, this@OutingTileService, nowMillis)
            timeline.addTimelineEntry(entry(outing(content, texts)).setValidity(validity).build())
        }
        return timeline.build()
    }

    private fun entry(layout: LayoutElement) = TimelineEntry.Builder().setLayout(Layout.fromLayoutElement(layout))

    private fun MaterialScope.rest(): LayoutElement = primaryLayout(
        titleSlot = { text(getString(R.string.watch_menu_start).layoutString) },
        mainSlot = {
            buttonGroup {
                buttonGroupItem { start(WorkoutKind.WALK, Entry.WALK) }
                buttonGroupItem { start(WorkoutKind.RIDE, Entry.RIDE) }
            }
        },
        bottomSlot = {
            iconEdgeButton(
                onClick = open(Entry.MAP),
                modifier = LayoutModifier.contentDescription(getString(R.string.map)),
                colors = ButtonColors(containerColor = GRAY.argb, iconColor = WHITE.argb),
            ) { sign(R.drawable.ic_map) }
        },
    )

    private fun MaterialScope.start(kind: WorkoutKind, entry: Entry): LayoutElement =
        plate(entry, kind.icon, getString(kind.title), ButtonColors(GREEN.argb, WHITE.argb))

    private fun MaterialScope.outing(content: FaceContent, texts: FaceTexts): LayoutElement = primaryLayout(
        titleSlot = (texts.title ?: texts.text.takeIf { content is FaceContent.Recording })?.let { title ->
            { text(title.layoutString) }
        },
        mainSlot = {
            if (content is FaceContent.Route) {
                route(texts)
            } else {
                plate(Entry.MAP, texts.icon, texts.description, ButtonColors(GRAY.argb, LIGHT_GREEN.argb))
            }
        },
    )

    private fun MaterialScope.route(texts: FaceTexts): LayoutElement = graphicDataCard(
        onClick = open(Entry.MAP),
        modifier = LayoutModifier.contentDescription(texts.description),
        height = expand(),
        colors = CardColors(
            backgroundColor = GRAY.argb,
            titleColor = WHITE.argb,
            contentColor = WHITE.argb,
            graphicProgressIndicatorColors = ProgressIndicatorColors(LIGHT_GREEN.argb, TRACK.argb),
            graphicIconColor = WHITE.argb,
        ),
        graphic = {
            constructGraphic(
                mainContent = { circularProgressIndicator(staticProgress = texts.done.toFloat()) },
                iconContent = { sign(texts.icon) },
            )
        },
        // Beside the ring there is room for a time; words go smaller.
        title = {
            val isTime = texts.text.length <= TIME_LENGTH
            text(texts.text.layoutString, typography = if (isTime) Typography.DISPLAY_SMALL else Typography.TITLE_SMALL)
        },
    )

    private fun MaterialScope.plate(entry: Entry, icon: Int, name: String, colors: ButtonColors) = iconButton(
        onClick = open(entry),
        iconContent = { sign(icon) },
        modifier = LayoutModifier.contentDescription(name),
        width = expand(),
        height = expand(),
        colors = colors,
    )

    private fun MaterialScope.sign(icon: Int) = icon(imageResource(androidImageResource(icon)))

    private fun open(entry: Entry): Clickable = clickable(
        action = launchAction(
            ComponentName(this, MapActivity::class.java),
            mapOf(Entry.EXTRA to stringExtra(entry.name)),
        ),
        id = entry.name,
    )

    private companion object {
        const val TIME_LENGTH = 5

        // Dark's m_goodSurface and m_good (libs/wearable/look.cpp): of the start button and the way done.
        const val GREEN = 0xFF248A3D.toInt()
        const val LIGHT_GREEN = 0xFF30D158.toInt()
        const val GRAY = 0xFF2C2C2E.toInt()
        const val TRACK = 0xFF48484A.toInt()
        const val WHITE = 0xFFFFFFFF.toInt()
    }
}
