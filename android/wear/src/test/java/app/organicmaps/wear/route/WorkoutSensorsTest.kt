package app.organicmaps.wear.route

import androidx.health.services.client.data.DataType
import androidx.health.services.client.data.ExerciseType
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class WorkoutSensorsTest {
    private val heart: DataType<*, *> = DataType.HEART_RATE_BPM
    private val steps: DataType<*, *> = DataType.STEPS_TOTAL
    private val kcal: DataType<*, *> = DataType.CALORIES_TOTAL
    private val wanted: Set<DataType<*, *>> = setOf(heart, steps, kcal)
    private val hike = listOf(ExerciseType.HIKING, ExerciseType.WALKING)

    /** A hike is measured as hiking, as on watchOS, where the watch measures it as well as a walk (review 4, P2-12). */
    @Test
    fun aHikeIsHikingWhereTheWatchMeasuresIt() {
        val all = mapOf(ExerciseType.HIKING to wanted, ExerciseType.WALKING to wanted)
        assertEquals(ExerciseType.HIKING, WorkoutSensors.choose(hike, all::get, wanted))
        // What is not allowed does not count against hiking.
        val noSteps = mapOf(ExerciseType.HIKING to setOf(heart), ExerciseType.WALKING to setOf(heart, steps))
        assertEquals(ExerciseType.HIKING, WorkoutSensors.choose(hike, noSteps::get, setOf(heart)))
    }

    @Test
    fun aWalkIsTakenWhereHikingIsMissingOrMeasuresLess() {
        val noHiking = mapOf(ExerciseType.WALKING to wanted)
        assertEquals(ExerciseType.WALKING, WorkoutSensors.choose(hike, noHiking::get, wanted))
        val fewer = mapOf(ExerciseType.HIKING to setOf(heart), ExerciseType.WALKING to wanted)
        assertEquals(ExerciseType.WALKING, WorkoutSensors.choose(hike, fewer::get, wanted))
        assertNull(WorkoutSensors.choose(hike, emptyMap<ExerciseType, Set<DataType<*, *>>>()::get, wanted))
    }
}
