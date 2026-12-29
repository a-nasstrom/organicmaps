package app.organicmaps.wear.map

import android.content.Context
import android.icu.util.LocaleData
import android.icu.util.ULocale
import app.organicmaps.wear.route.BackSetting
import app.organicmaps.wear.ui.PanelForm

/** Where the bookmarks' names go, as the phone's setting (wearable::UserLayer::NamePlacement order). */
internal enum class NamePlacement { BOTTOM, RIGHT, HIDDEN }

/** The [View] chosen, as the phone's appearance setting; automatic is light or dark by the sun at the user's place. */
internal enum class Appearance {
    AUTO,
    LIGHT,
    DARK,
    NEON_BLUE,
    ROADSTER,
}

/**
 * The map's layers and settings, as the watchOS app's (MapModel.swift, the Layers and Settings screens), with its
 * defaults: the outdoors style with the terrain where its files are, the appearance by the sun, the units of the
 * watch's region.
 */
internal data class MapSettings(
    val outdoors: Boolean = true,
    val appearance: Appearance = Appearance.AUTO,
    val terrain: Boolean = true,
    val hikingTrails: Boolean = false,
    val cyclingTrails: Boolean = false,
    /** The +/- buttons over the map: off, the double tap and the crown or the bezel zoom. */
    val zoomButtons: Boolean = false,
    val largeFont: Boolean = false,
    val imperialUnits: Boolean = false,
    val compass: Boolean = true,
    /** Downloads over the watch's own mobile data too, not only Wi-Fi, as the phone's setting. */
    val mobileData: Boolean = true,
    /** Navigating, zooms out when moving faster. */
    val autoZoom: Boolean = true,
    /** The taps on the wrist before turns. */
    val turnTaps: Boolean = true,
    /** "Stop navigation?" before it stops. */
    val stopConfirmation: Boolean = true,
    /** Where the Back card leads by. */
    val backSetting: BackSetting = BackSetting.TRACK,
    /** The turns spoken. */
    val voice: Boolean = true,
    /** How exact the positions are while navigating. */
    val gpsMode: GpsMode = GpsMode.AUTO,
    /** Beats a minute, for the heart rate's zones; 0 when the user has not told it. */
    val maxHeartRate: Int = 0,
    /** A workout's time stands while the user does. */
    val autoPause: Boolean = true,
    /** 3, 2, 1 before an outing. */
    val startCountdown: Boolean = true,
    val laps: Boolean = false,
    /** The workouts are written to the phone's Health Connect. */
    val healthConnect: Boolean = false,
    val namePlacement: NamePlacement = NamePlacement.BOTTOM,
    /** The panel over the map during an outing. */
    val panelForm: PanelForm = PanelForm.USUAL,
    /** For trials, in debug builds only: the map's tilt on an outing, by the core (kTiltAuto), or 0 for none. */
    val tiltDegrees: Int = TILT_AUTO,
) {
    /** A kilometer or a mile, as the splits of a workout. */
    val splitMeters: Double get() = if (imperialUnits) METERS_PER_MILE else METERS_PER_KM
    val lapMeters: Double? get() = splitMeters.takeIf { laps }

    companion object {
        private const val PREFS = "map"
        const val TILT_AUTO = -1

        /** What the trial's row goes through. */
        val TILT_CHOICES = listOf(TILT_AUTO, 0, 20, 25, 30, 35)

        /** Maps and terrain over mobile data too, for a download that goes on without the app's screens. */
        fun allowsMobileData(context: Context): Boolean = context
            .getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            .getBoolean(KEY_MOBILE_DATA, MapSettings().mobileData)

        fun load(context: Context): MapSettings {
            val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            val defaults = MapSettings()
            return MapSettings(
                outdoors = prefs.getBoolean(KEY_OUTDOORS, defaults.outdoors),
                appearance =
                    prefs.getString(KEY_APPEARANCE, null)?.let { name ->
                        Appearance.entries.firstOrNull { it.name == name }
                    } ?: defaults.appearance,
                terrain = prefs.getBoolean(KEY_TERRAIN, defaults.terrain),
                hikingTrails = prefs.getBoolean(KEY_HIKING, defaults.hikingTrails),
                cyclingTrails = prefs.getBoolean(KEY_CYCLING, defaults.cyclingTrails),
                zoomButtons = prefs.getBoolean(KEY_ZOOM_BUTTONS, defaults.zoomButtons),
                largeFont = prefs.getBoolean(KEY_LARGE_FONT, defaults.largeFont),
                imperialUnits = prefs.getBoolean(KEY_IMPERIAL, isImperialRegion()),
                compass = prefs.getBoolean(KEY_COMPASS, defaults.compass),
                mobileData = prefs.getBoolean(KEY_MOBILE_DATA, defaults.mobileData),
                autoZoom = prefs.getBoolean(KEY_AUTO_ZOOM, defaults.autoZoom),
                turnTaps = prefs.getBoolean(KEY_TURN_TAPS, defaults.turnTaps),
                stopConfirmation = prefs.getBoolean(KEY_STOP_CONFIRMATION, defaults.stopConfirmation),
                backSetting =
                    BackSetting.entries.firstOrNull { it.name == prefs.getString(KEY_BACK, null) }
                        ?: defaults.backSetting,
                voice = prefs.getBoolean(KEY_VOICE, defaults.voice),
                gpsMode =
                    GpsMode.entries.firstOrNull { it.name == prefs.getString(KEY_GPS_MODE, null) } ?: defaults.gpsMode,
                maxHeartRate = prefs.getInt(KEY_MAX_HEART_RATE, defaults.maxHeartRate),
                autoPause = prefs.getBoolean(KEY_AUTO_PAUSE, defaults.autoPause),
                startCountdown = prefs.getBoolean(KEY_START_COUNTDOWN, defaults.startCountdown),
                laps = prefs.getBoolean(KEY_LAPS, defaults.laps),
                healthConnect = prefs.getBoolean(KEY_HEALTH_CONNECT, defaults.healthConnect),
                namePlacement =
                    NamePlacement.entries.firstOrNull { it.name == prefs.getString(KEY_NAME_PLACEMENT, null) }
                        ?: defaults.namePlacement,
                panelForm =
                    PanelForm.entries.firstOrNull { it.name == prefs.getString(KEY_PANEL_FORM, null) }
                        ?: defaults.panelForm,
                tiltDegrees = prefs.getInt(KEY_TILT, defaults.tiltDegrees),
            )
        }

        fun save(context: Context, settings: MapSettings) {
            context
                .getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit()
                .putBoolean(KEY_OUTDOORS, settings.outdoors)
                .putString(KEY_APPEARANCE, settings.appearance.name)
                .putBoolean(KEY_TERRAIN, settings.terrain)
                .putBoolean(KEY_HIKING, settings.hikingTrails)
                .putBoolean(KEY_CYCLING, settings.cyclingTrails)
                .putBoolean(KEY_ZOOM_BUTTONS, settings.zoomButtons)
                .putBoolean(KEY_LARGE_FONT, settings.largeFont)
                .putBoolean(KEY_IMPERIAL, settings.imperialUnits)
                .putBoolean(KEY_COMPASS, settings.compass)
                .putBoolean(KEY_MOBILE_DATA, settings.mobileData)
                .putBoolean(KEY_AUTO_ZOOM, settings.autoZoom)
                .putBoolean(KEY_TURN_TAPS, settings.turnTaps)
                .putBoolean(KEY_STOP_CONFIRMATION, settings.stopConfirmation)
                .putString(KEY_BACK, settings.backSetting.name)
                .putBoolean(KEY_VOICE, settings.voice)
                .putString(KEY_GPS_MODE, settings.gpsMode.name)
                .putInt(KEY_MAX_HEART_RATE, settings.maxHeartRate)
                .putBoolean(KEY_AUTO_PAUSE, settings.autoPause)
                .putBoolean(KEY_START_COUNTDOWN, settings.startCountdown)
                .putBoolean(KEY_LAPS, settings.laps)
                .putBoolean(KEY_HEALTH_CONNECT, settings.healthConnect)
                .putString(KEY_NAME_PLACEMENT, settings.namePlacement.name)
                .putString(KEY_PANEL_FORM, settings.panelForm.name)
                .putInt(KEY_TILT, settings.tiltDegrees)
                .apply()
        }

        // Feet and miles, by default as the watch's region.
        private fun isImperialRegion(): Boolean =
            LocaleData.getMeasurementSystem(ULocale.getDefault()) != LocaleData.MeasurementSystem.SI

        private const val KEY_OUTDOORS = "outdoors"
        private const val KEY_APPEARANCE = "appearance"
        private const val KEY_TERRAIN = "terrain"
        private const val KEY_HIKING = "hikingTrails"
        private const val KEY_CYCLING = "cyclingTrails"
        private const val KEY_ZOOM_BUTTONS = "zoomButtons"
        private const val KEY_LARGE_FONT = "largeFont"
        private const val KEY_IMPERIAL = "imperialUnits"
        private const val KEY_COMPASS = "compass"
        private const val KEY_MOBILE_DATA = "mobileData"
        private const val KEY_AUTO_ZOOM = "autoZoom"
        private const val KEY_TURN_TAPS = "turnTaps"
        private const val KEY_STOP_CONFIRMATION = "stopConfirmation"
        private const val KEY_BACK = "backLeads"
        private const val KEY_VOICE = "voice"
        private const val KEY_GPS_MODE = "gpsMode"
        private const val KEY_MAX_HEART_RATE = "maxHeartRate"
        private const val KEY_AUTO_PAUSE = "autoPause"
        private const val KEY_START_COUNTDOWN = "startCountdown"
        private const val KEY_LAPS = "laps"
        private const val KEY_HEALTH_CONNECT = "healthConnect"
        private const val KEY_NAME_PLACEMENT = "namePlacement"
        private const val KEY_PANEL_FORM = "panelForm"
        private const val KEY_TILT = "tiltDegrees"
        private const val METERS_PER_KM = 1000.0
        private const val METERS_PER_MILE = 1609.344
    }
}
