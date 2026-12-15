package app.organicmaps.wear.ui

/** Where the map leads: its menu, the selected place, the maps on the watch, the planned route's overview. */
internal class MapLinks(
    val menu: () -> Unit,
    val place: () -> Unit,
    val maps: () -> Unit,
    val routeOverview: () -> Unit,
)
