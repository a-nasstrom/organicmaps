package app.organicmaps.wear.ui

import android.annotation.SuppressLint
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.absolutePadding
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.wrapContentWidth
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.GenericShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathOperation
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.Text
import app.organicmaps.wear.R
import app.organicmaps.wear.route.SkipWords

/**
 * TRIAL, for the owner's choice only: the letter and the distance on a dark plate over the system's button by the rim,
 * cut to the map's part beside the panel.
 */
internal object TrialStopCard {
    @SuppressLint("PrivateApi")
    fun isOn(): Boolean {
        val get = Class.forName("android.os.SystemProperties").getMethod("get", String::class.java)
        return get.invoke(null, "debug.skiplook") == "b"
    }
}

@Composable
internal fun BoxScope.TrialStopCard(distance: String, places: MapCardPlaces, panelWidth: Dp, onSkip: () -> Unit) {
    val main = rememberMainAction(R.string.placepage_remove_stop, onSkip)
    Column(
        Modifier.align(Alignment.BottomCenter).fillMaxWidth().then(places.onCard),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        // Over the middle of the button seen: beside a panel the rim takes some at the right.
        val aside = if (panelWidth > 0.dp) Modifier.absolutePadding(left = panelWidth, right = CUT_RIM) else Modifier
        Plate(distance, aside)
        if (panelWidth > 0.dp) {
            val shape = cutShape(places.screen, panelWidth)
            Box(
                Modifier
                    .fillMaxWidth()
                    .height(CUT_HEIGHT)
                    .overMap()
                    .clip(shape)
                    .background(palette.action)
                    .then(main.modifier)
                    .clickable(onClick = onSkip),
            ) {
                Box(
                    Modifier
                        .absolutePadding(left = panelWidth, right = CUT_RIM + 6.dp, top = 7.dp)
                        .fillMaxWidth(),
                    Alignment.TopCenter,
                ) {
                    Text(
                        SkipWords.SKIP,
                        color = Color.White,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 1,
                    )
                }
            }
        } else {
            EdgeButton(
                onSkip,
                main.modifier.overMap(),
                EdgeButtonSize.Small,
                colors = ButtonDefaults.buttonColors(containerColor = palette.action, contentColor = Color.White),
            ) {
                Text(
                    SkipWords.SKIP,
                    Modifier.wrapContentWidth(unbounded = true),
                    fontSize = 15.sp,
                    fontWeight = FontWeight.SemiBold,
                    maxLines = 1,
                    softWrap = false,
                    overflow = TextOverflow.Visible,
                )
            }
        }
    }
}

@Composable
private fun Plate(distance: String, modifier: Modifier) {
    Row(
        modifier
            .padding(bottom = 3.dp)
            .background(palette.panel, CircleShape)
            .height(26.dp)
            .padding(start = 4.dp, end = 10.dp),
        Arrangement.spacedBy(5.dp),
        Alignment.CenterVertically,
    ) {
        Box(Modifier.size(18.dp).background(ORANGE, CircleShape), Alignment.Center) {
            Text("B", color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.Bold)
        }
        Text(distance, color = palette.primaryText, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1)
    }
}

// The map's part of the bottom of the round screen, a little inside the rim.
private fun cutShape(screen: Dp, panelWidth: Dp) = GenericShape { size, _ ->
    val px = size.width / screen.value
    val gap = 3 * px
    val corner = CornerRadius(14 * px)
    val rim = Path().apply { addOval(Rect(gap, size.height - size.width + gap, size.width - gap, size.height - gap)) }
    val part =
        Path().apply {
            addRoundRect(RoundRect(Rect(panelWidth.value * px + gap, 0f, size.width, size.height * 2), corner))
        }
    addPath(Path.combine(PathOperation.Intersect, rim, part))
}

private val ORANGE = Color(0xFFFF9900)
private val CUT_HEIGHT = 50.dp
private val CUT_RIM = 26.dp
