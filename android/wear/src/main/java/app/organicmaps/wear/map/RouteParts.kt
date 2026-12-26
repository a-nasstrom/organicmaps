package app.organicmaps.wear.map

/**
 * What the map draws of a route besides its line: a way back's [breaks], from and to in meters along it, as an
 * approach; the segments over the [ground], by their first points, dashed; a trail's or a track's [name] along it.
 */
internal class RouteParts(
    val breaks: DoubleArray = DoubleArray(0),
    val ground: IntArray = IntArray(0),
    val name: String = "",
) {
    companion object {
        val NONE = RouteParts()
    }
}
