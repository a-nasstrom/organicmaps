package app.organicmaps.wear.ui

/**
 * Where the map leads: the menu, the search, the selected place, the maps on the watch, the planned route's overview or
 * what is left of the one being followed, the trail or the way of a workout shown.
 */
internal class MapLinks(
    val menu: () -> Unit,
    val search: () -> Unit,
    val place: () -> Unit,
    val maps: () -> Unit,
    val route: () -> Unit,
    val shownWay: () -> Unit,
)

/** Where the screen of a round trip leads: the map, the list of a wish and of the start, the route of one found. */
internal class LoopLinks(
    val map: () -> Unit,
    val wish: (LoopWish) -> Unit,
    val start: () -> Unit,
    val planned: () -> Unit,
)

/** Where the list of an end of the route leads. */
internal class RouteEndLinks(val back: () -> Unit, val map: () -> Unit, val search: () -> Unit, val marks: () -> Unit)
