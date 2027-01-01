package app.organicmaps.wear.route

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class FollowedRouteTest {
    @get:Rule
    val folder = TemporaryFolder()

    @Test
    fun isReadBackAsWritten() {
        val file = folder.newFile("workout.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f, 46.64f, 14.32f)
        FollowedRoute(RouteType.BICYCLE, "Ridge", line).write(file)
        val read = FollowedRoute.read(file)
        assertEquals(RouteType.BICYCLE, read?.type)
        assertEquals("Ridge", read?.name)
        assertArrayEquals(line, read?.latLons, 0f)
    }

    @Test
    fun noneWithoutAFileOrALine() {
        assertNull(FollowedRoute.read(folder.root.resolve("none")))
        val broken = folder.newFile("broken")
        broken.writeBytes(byteArrayOf(1, 2, 3))
        assertNull(FollowedRoute.read(broken))
        val point = folder.newFile("point")
        FollowedRoute(RouteType.PEDESTRIAN, "", floatArrayOf(1f, 2f)).write(point)
        assertNull(FollowedRoute.read(point))
    }

    /** The stops left are kept with the line, to be told again after a recovery (review 2 P1-6). */
    @Test
    fun keepsTheStopsLeft() {
        val file = folder.newFile("stops.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f, 46.64f, 14.32f)
        val stops = listOf(Navigator.Point("Hut", 46.63, 14.31), Navigator.Point("", 46.635, 14.315))
        FollowedRoute(RouteType.PEDESTRIAN, "Loop", line, stops).write(file)
        val read = FollowedRoute.read(file)
        assertEquals(
            listOf("Hut" to (46.63 to 14.31), "" to (46.635 to 14.315)),
            read?.stops?.map {
                it.name to
                    (it.lat to it.lon)
            },
        )
    }

    /** The breaks of a way back are kept: after a kill too it is the map's proposal there. */
    @Test
    fun keepsTheBreaksOfAWayBack() {
        val file = folder.newFile("back.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        val breaks = doubleArrayOf(120.5, 480.25)
        FollowedRoute(RouteType.PEDESTRIAN, "Start", line, entry = FollowedRoute.Entry(breaks = breaks)).write(file)
        assertArrayEquals(breaks, FollowedRoute.read(file)!!.entry.breaks, 0.0)
        FollowedRoute(RouteType.PEDESTRIAN, "Trail", line).write(file)
        val read = FollowedRoute.read(file)!!
        assertEquals(0, read.entry.breaks.size)
        // Nothing of the core is asked for it.
        assertNull(read.resumeWayBack(0.0, 46.62, 14.30))
    }

    /** The history's name of an outing on a way back is kept over a kill: not the way back's own. */
    @Test
    fun keepsTheOutingsNameOnAWayBack() {
        val file = folder.newFile("named.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        for (name in listOf("Lakeside", "", null)) {
            FollowedRoute(RouteType.PEDESTRIAN, "Start", line, entry = FollowedRoute.Entry(outingName = name))
                .write(file)
            val read = FollowedRoute.read(file)!!
            assertEquals("Start", read.name)
            assertEquals(name, read.entry.outingName)
        }
    }

    /** The stops after a start marked on the map keep their letters over a kill. */
    @Test
    fun keepsWhetherTheStartWasMarked() {
        val file = folder.newFile("letters.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        for (isMarked in listOf(true, false)) {
            FollowedRoute(RouteType.PEDESTRIAN, "Hut", line, entry = FollowedRoute.Entry(isStartMarked = isMarked))
                .write(file)
            assertEquals(isMarked, FollowedRoute.read(file)!!.entry.isStartMarked)
        }
    }

    /** Of another way than the usual one: built anew after a kill without them the route turns back to that. */
    @Test
    fun keepsTheKnownRoads() {
        val file = folder.newFile("other.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        val roads = "251201 Austria_Carinthia\n12 0 4,15 2 2\n"
        // One longer than a text of the file format may be.
        for (known in listOf(roads, roads.repeat(3000), "")) {
            FollowedRoute(RouteType.PEDESTRIAN, "Hut", line, entry = FollowedRoute.Entry(knownRoads = known))
                .write(file)
            assertEquals(known, FollowedRoute.read(file)!!.entry.knownRoads)
        }
        // Of the version before they were kept: all but their count and what came after them.
        val bytes = file.readBytes().dropLast(Int.SIZE_BYTES + 2).toByteArray()
        java.nio.ByteBuffer.wrap(bytes).putInt(9)
        file.writeBytes(bytes)
        val read = FollowedRoute.read(file)!!
        assertEquals("Hut", read.name)
        assertEquals("", read.entry.knownRoads)
    }

    /** Killed on the approach or after it, whether the workout waited for the start or not; older files do not tell. */
    @Test
    fun keepsWhetherItIsOnTheApproach() {
        val file = folder.newFile("approach.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        for ((isOnApproach, isUnderWay) in listOf(true to false, false to true, true to true)) {
            val entry = FollowedRoute.Entry(isOnApproach = isOnApproach, isUnderWay = isUnderWay)
            FollowedRoute(RouteType.PEDESTRIAN, "Trail", line, entry = entry).write(file)
            val read = FollowedRoute.read(file)!!
            assertEquals(isOnApproach, read.entry.isOnApproach)
            assertEquals(isUnderWay, read.entry.isUnderWay)
        }
        val bytes = file.readBytes().dropLast(2).toByteArray()
        java.nio.ByteBuffer.wrap(bytes).putInt(10)
        file.writeBytes(bytes)
        val read = FollowedRoute.read(file)!!
        assertEquals("Trail", read.name)
        assertFalse(read.entry.isOnApproach)
        assertFalse(read.entry.isUnderWay)
    }

    /** The mark a way back leads to is kept over a kill: the outing goes on there, and ends at the start, 0. */
    @Test
    fun keepsTheMarkOfAWayBack() {
        val file = folder.newFile("mark.route")
        val line = floatArrayOf(46.62f, 14.30f, 46.63f, 14.31f)
        for (mark in listOf(2, 0, null)) {
            FollowedRoute(RouteType.PEDESTRIAN, "Mark 2", line, entry = FollowedRoute.Entry(backMark = mark))
                .write(file)
            assertEquals(mark, FollowedRoute.read(file)!!.finish.backMark)
        }
    }

    /** A file of the first version, without stops, is still read. */
    @Test
    fun readsTheFirstVersion() {
        val file = folder.newFile("v1.route")
        java.io.DataOutputStream(file.outputStream()).use { out ->
            out.writeInt(1)
            out.writeInt(RouteType.BICYCLE.code)
            out.writeUTF("Ridge")
            out.writeInt(4)
            floatArrayOf(1f, 2f, 3f, 4f).forEach(out::writeFloat)
        }
        val read = FollowedRoute.read(file)
        assertEquals(RouteType.BICYCLE, read?.type)
        assertEquals(emptyList<Navigator.Point>(), read?.stops)
        // Older versions went on along the line.
        assertFalse(read!!.isRoads)
    }

    /** A route by the roads is kept so: recovered, it is built anew by the roads (C1). */
    @Test
    fun keepsTheCourse() {
        val file = folder.newFile("roads.route")
        FollowedRoute(RouteType.PEDESTRIAN, "Hut", floatArrayOf(1f, 2f, 3f, 4f), isRoads = true).write(file)
        assertTrue(FollowedRoute.read(file)!!.isRoads)
        FollowedRoute(RouteType.PEDESTRIAN, "Track", floatArrayOf(1f, 2f, 3f, 4f)).write(file)
        assertFalse(FollowedRoute.read(file)!!.isRoads)
    }

    /** Where a far trail was entered is kept: at its nearest point or at its start (review 9 P1-4). */
    @Test
    fun keepsWhereItWasEntered() {
        val file = folder.newFile("nearest.route")
        val line = floatArrayOf(1f, 2f, 3f, 4f)
        FollowedRoute(RouteType.PEDESTRIAN, "Trail", line, entry = FollowedRoute.Entry(isNearest = true)).write(file)
        assertTrue(FollowedRoute.read(file)!!.entry.isNearest)
        assertEquals(0, FollowedRoute.read(file)!!.entry.approach.size)
        val approach = floatArrayOf(5f, 6f, 1f, 2f)
        FollowedRoute(RouteType.PEDESTRIAN, "Trail", line, entry = FollowedRoute.Entry(approach = approach)).write(file)
        assertArrayEquals(approach, FollowedRoute.read(file)!!.entry.approach, 0f)
        FollowedRoute(RouteType.PEDESTRIAN, "Trail", line).write(file)
        assertFalse(FollowedRoute.read(file)!!.entry.isNearest)
    }

    /** Killed on the approach, the kept line is gone to from its first point, never entered anew (review 9 P1-4). */
    @Test
    fun recoveredLineIsNotEnteredAnew() {
        val line = floatArrayOf(1f, 2f, 3f, 4f)
        val course = FollowedRoute.ResumeCourse(false, null, line, hasApproach = true).course as Course.OfTrack
        assertTrue(course.fromStart)
        assertTrue(course.hasApproach)
        assertArrayEquals(line, course.latLons, 0f)
        assertEquals(Course.Roads, FollowedRoute.ResumeCourse(true, null, line, false).course)
    }
}
