package app.organicmaps.wear.ui

/**
 * Where the map leads: the menu, the search, the selected place, the maps on the watch, the route's overview, what is
 * left while navigating.
 */
internal class MapLinks(
    val menu: () -> Unit,
    val search: () -> Unit,
    val place: () -> Unit,
    val maps: () -> Unit,
    val routeOverview: () -> Unit,
    val navigation: () -> Unit,
)
