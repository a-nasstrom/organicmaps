package app.organicmaps.wear.map

import android.content.Context
import android.icu.util.LocaleData
import android.icu.util.ULocale

/** Where the bookmarks' names go, as the phone's setting (wearable::UserLayer::NamePlacement order). */
internal enum class NamePlacement { BOTTOM, RIGHT, HIDDEN }

/** Light or dark map, as the phone's appearance setting; automatic follows the sun at the user's place. */
internal enum class Appearance {
    AUTO,
    LIGHT,
    DARK,
}

/**
 * The map's layers and settings, as the watchOS app's (MapModel.swift, the Layers and Settings screens), with its
 * defaults: everything off but the compass, the appearance by the sun, the units of the watch's region.
 */
internal data class MapSettings(
    val outdoors: Boolean = false,
    val appearance: Appearance = Appearance.AUTO,
    val terrain: Boolean = false,
    val hikingTrails: Boolean = false,
    val cyclingTrails: Boolean = false,
    val subway: Boolean = false,
    val zoomButtons: Boolean = false,
    val buildings3d: Boolean = false,
    val largeFont: Boolean = false,
    val transliteration: Boolean = false,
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
    /** The turns spoken. */
    val voice: Boolean = true,
    /** How exact the positions are while navigating. */
    val gpsMode: GpsMode = GpsMode.AUTO,
    /** Beats a minute, for the heart rate's zones; 0 when the user has not told it. */
    val maxHeartRate: Int = 0,
    /** A workout's time stands while the user does. */
    val autoPause: Boolean = true,
    val laps: Boolean = false,
    /**
     * Kilograms carried on a walk (a backpack), 0 for none: the energy of the walks started after it is set
     * (wearable::WorkoutEnergy). As the watchOS setting.
     */
    val loadKg: Double = 0.0,
    /** The workouts are written to the phone's Health Connect. */
    val healthConnect: Boolean = false,
    val namePlacement: NamePlacement = NamePlacement.BOTTOM,
) {
    /** A kilometer or a mile, as the splits of a workout. */
    val splitMeters: Double get() = if (imperialUnits) METERS_PER_MILE else METERS_PER_KM
    val lapMeters: Double? get() = splitMeters.takeIf { laps }

    companion object {
        private const val PREFS = "map"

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
                subway = prefs.getBoolean(KEY_SUBWAY, defaults.subway),
                zoomButtons = prefs.getBoolean(KEY_ZOOM_BUTTONS, defaults.zoomButtons),
                buildings3d = prefs.getBoolean(KEY_BUILDINGS_3D, defaults.buildings3d),
                largeFont = prefs.getBoolean(KEY_LARGE_FONT, defaults.largeFont),
                transliteration = prefs.getBoolean(KEY_TRANSLITERATION, defaults.transliteration),
                imperialUnits = prefs.getBoolean(KEY_IMPERIAL, isImperialRegion()),
                compass = prefs.getBoolean(KEY_COMPASS, defaults.compass),
                mobileData = prefs.getBoolean(KEY_MOBILE_DATA, defaults.mobileData),
                autoZoom = prefs.getBoolean(KEY_AUTO_ZOOM, defaults.autoZoom),
                turnTaps = prefs.getBoolean(KEY_TURN_TAPS, defaults.turnTaps),
                stopConfirmation = prefs.getBoolean(KEY_STOP_CONFIRMATION, defaults.stopConfirmation),
                voice = prefs.getBoolean(KEY_VOICE, defaults.voice),
                gpsMode =
                    GpsMode.entries.firstOrNull { it.name == prefs.getString(KEY_GPS_MODE, null) } ?: defaults.gpsMode,
                maxHeartRate = prefs.getInt(KEY_MAX_HEART_RATE, defaults.maxHeartRate),
                autoPause = prefs.getBoolean(KEY_AUTO_PAUSE, defaults.autoPause),
                laps = prefs.getBoolean(KEY_LAPS, defaults.laps),
                loadKg = prefs.getFloat(KEY_LOAD_KG, defaults.loadKg.toFloat()).toDouble(),
                healthConnect = prefs.getBoolean(KEY_HEALTH_CONNECT, defaults.healthConnect),
                namePlacement =
                    NamePlacement.entries.firstOrNull { it.name == prefs.getString(KEY_NAME_PLACEMENT, null) }
                        ?: defaults.namePlacement,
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
                .putBoolean(KEY_SUBWAY, settings.subway)
                .putBoolean(KEY_ZOOM_BUTTONS, settings.zoomButtons)
                .putBoolean(KEY_BUILDINGS_3D, settings.buildings3d)
                .putBoolean(KEY_LARGE_FONT, settings.largeFont)
                .putBoolean(KEY_TRANSLITERATION, settings.transliteration)
                .putBoolean(KEY_IMPERIAL, settings.imperialUnits)
                .putBoolean(KEY_COMPASS, settings.compass)
                .putBoolean(KEY_MOBILE_DATA, settings.mobileData)
                .putBoolean(KEY_AUTO_ZOOM, settings.autoZoom)
                .putBoolean(KEY_TURN_TAPS, settings.turnTaps)
                .putBoolean(KEY_STOP_CONFIRMATION, settings.stopConfirmation)
                .putBoolean(KEY_VOICE, settings.voice)
                .putString(KEY_GPS_MODE, settings.gpsMode.name)
                .putInt(KEY_MAX_HEART_RATE, settings.maxHeartRate)
                .putBoolean(KEY_AUTO_PAUSE, settings.autoPause)
                .putBoolean(KEY_LAPS, settings.laps)
                .putFloat(KEY_LOAD_KG, settings.loadKg.toFloat())
                .putBoolean(KEY_HEALTH_CONNECT, settings.healthConnect)
                .putString(KEY_NAME_PLACEMENT, settings.namePlacement.name)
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
        private const val KEY_SUBWAY = "subway"
        private const val KEY_ZOOM_BUTTONS = "zoomButtons"
        private const val KEY_BUILDINGS_3D = "buildings3d"
        private const val KEY_LARGE_FONT = "largeFont"
        private const val KEY_TRANSLITERATION = "transliteration"
        private const val KEY_IMPERIAL = "imperialUnits"
        private const val KEY_COMPASS = "compass"
        private const val KEY_MOBILE_DATA = "mobileData"
        private const val KEY_AUTO_ZOOM = "autoZoom"
        private const val KEY_TURN_TAPS = "turnTaps"
        private const val KEY_STOP_CONFIRMATION = "stopConfirmation"
        private const val KEY_VOICE = "voice"
        private const val KEY_GPS_MODE = "gpsMode"
        private const val KEY_MAX_HEART_RATE = "maxHeartRate"
        private const val KEY_AUTO_PAUSE = "autoPause"
        private const val KEY_LAPS = "laps"
        private const val KEY_LOAD_KG = "loadKg"
        private const val KEY_HEALTH_CONNECT = "healthConnect"
        private const val KEY_NAME_PLACEMENT = "namePlacement"
        private const val METERS_PER_KM = 1000.0
        private const val METERS_PER_MILE = 1609.344
    }
}
