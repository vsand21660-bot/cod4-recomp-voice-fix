package com.mw2.recomp

import kotlin.math.cos
import kotlin.math.sin
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The gyroscope and a finger turn the view the same way, in every way the
 * phone is held and with each setting of Invert looking up and down and left
 * and right (aw-recomp#11: the gyroscope looked down where a swipe up looked
 * up, with the switch on or off, which a switch that turns both together
 * cannot put right).
 *
 * The phones are built from what the system says of them, not from what
 * GyroLook does: the game rotation vector takes the phone's axes (X to the
 * right of its natural screen, Y to its natural top, Z out of the screen) to
 * the world's (X east, Y north, Z up), and the display is at ROTATION_90 when
 * the phone has been turned a quarter anticlockwise from its natural
 * position (Display.getRotation), at ROTATION_270 when clockwise.
 */
class LookDirectionTest {

    private class Attitude(val x: Float, val y: Float, val z: Float, val w: Float) {
        operator fun times(o: Attitude) = Attitude(
            w * o.x + x * o.w + y * o.z - z * o.y,
            w * o.y - x * o.z + y * o.w + z * o.x,
            w * o.z + x * o.y - y * o.x + z * o.w,
            w * o.w - x * o.x - y * o.y - z * o.z,
        )
    }

    private fun about(x: Float, y: Float, z: Float, degrees: Float): Attitude {
        val half = Math.toRadians(degrees.toDouble()).toFloat() / 2f
        return Attitude(x * sin(half), y * sin(half), z * sin(half), cos(half))
    }

    /**
     * A phone held up in front of a player who faces north, its screen
     * towards them, with the display at [rotation] (Surface.ROTATION_*),
     * then leaned back by [leanedBack] degrees. At rotation 0 the phone's Y
     * is up; at 1 its natural top edge points west (the screen's right is
     * the phone's -Y); at 3 east; at 2 down.
     */
    private fun held(rotation: Int, leanedBack: Float = 0f): Attitude {
        val quarterTurnsAnticlockwise = when (rotation) {
            1 -> 90f
            2 -> 180f
            3 -> -90f
            else -> 0f
        }
        return about(1f, 0f, 0f, leanedBack) * about(1f, 0f, 0f, 90f) * about(0f, 0f, 1f, quarterTurnsAnticlockwise)
    }

    /** What the view does for the phone going from [before] to [after]: right, then down, in degrees. */
    private fun turnBetween(before: Attitude, after: Attitude, rotation: Int): FloatArray {
        val gyro = GyroLook()
        val out = FloatArray(2)
        gyro.turn(before.x, before.y, before.z, before.w, 1_000_000_000L, rotation, out)
        assertTrue(gyro.turn(after.x, after.y, after.z, after.w, 1_005_000_000L, rotation, out))
        return out
    }

    // The player tips the top edge of the screen towards themselves (the
    // phone turns about the east-west axis, the top coming south): looking up.
    private fun tiltUp(rotation: Int, leanedBack: Float = 0f): FloatArray {
        val before = held(rotation, leanedBack)
        return turnBetween(before, about(1f, 0f, 0f, 0.5f) * before, rotation)
    }

    private fun tiltDown(rotation: Int, leanedBack: Float = 0f): FloatArray {
        val before = held(rotation, leanedBack)
        return turnBetween(before, about(1f, 0f, 0f, -0.5f) * before, rotation)
    }

    // The player turns the phone clockwise seen from above: looking right.
    private fun turnRight(rotation: Int, leanedBack: Float = 0f): FloatArray {
        val before = held(rotation, leanedBack)
        return turnBetween(before, about(0f, 0f, 1f, -0.5f) * before, rotation)
    }

    private fun turnLeft(rotation: Int): FloatArray {
        val before = held(rotation)
        return turnBetween(before, about(0f, 0f, 1f, 0.5f) * before, rotation)
    }

    private val rotations = intArrayOf(0, 1, 2, 3)
    private val combinations = listOf(
        LookInvert(horizontal = false, vertical = false),
        LookInvert(horizontal = false, vertical = true),
        LookInvert(horizontal = true, vertical = false),
        LookInvert(horizontal = true, vertical = true),
    )

    // A finger moving up the glass 8 pixels, and right across it: what the
    // overlay hands the runtime is the movement through the same switches.
    private fun swipeUp(invert: LookInvert) = invert.down(-8f)
    private fun swipeDown(invert: LookInvert) = invert.down(8f)
    private fun swipeRight(invert: LookInvert) = invert.right(8f)
    private fun swipeLeft(invert: LookInvert) = invert.right(-8f)

    private fun sign(value: Float) = if (value < 0f) -1 else if (value > 0f) 1 else 0

    @Test
    fun aSwipeUpAndATiltUpLookTheSameWayWhateverTheSwitches() {
        for (rotation in rotations) for (lean in floatArrayOf(0f, 35f, -20f)) {
            val up = tiltUp(rotation, lean)
            val down = tiltDown(rotation, lean)
            assertEquals("rotation $rotation, leaned back $lean", 0.5f, -up[1], 1e-3f)
            assertEquals("rotation $rotation, leaned back $lean", 0.5f, down[1], 1e-3f)
            for (invert in combinations) {
                val label = "rotation $rotation, leaned back $lean, invert vertical ${invert.vertical}"
                // Positive is downwards: up is negative and Invert turns it round.
                assertEquals(label, if (invert.vertical) 1 else -1, sign(swipeUp(invert)))
                assertEquals(label, sign(swipeUp(invert)), sign(invert.down(up[1])))
                assertEquals(label, sign(swipeDown(invert)), sign(invert.down(down[1])))
            }
        }
    }

    @Test
    fun aSwipeRightAndATurnRightLookTheSameWayWhateverTheSwitches() {
        // Sideways was never at fault: the turn about the vertical does not
        // depend on how the screen is turned, and this keeps it so.
        for (rotation in rotations) {
            val right = turnRight(rotation)
            val left = turnLeft(rotation)
            assertEquals(0.5f, right[0], 1e-3f)
            assertEquals(-0.5f, left[0], 1e-3f)
            assertEquals(0f, right[1], 1e-3f)
            for (invert in combinations) {
                val label = "rotation $rotation, invert horizontal ${invert.horizontal}"
                assertEquals(label, if (invert.horizontal) -1 else 1, sign(swipeRight(invert)))
                assertEquals(label, sign(swipeRight(invert)), sign(invert.right(right[0])))
                assertEquals(label, sign(swipeLeft(invert)), sign(invert.right(left[0])))
            }
        }
    }

    @Test
    fun theSameMovementOfThePhoneIsTheSameTurnInEveryLandscape() {
        // Tipping the top edge towards the player and turning clockwise is
        // the same hand movement whichever landscape the screen is in.
        val reference = tiltUp(0)
        val sideways = turnRight(0)
        for (rotation in rotations) {
            assertEquals(reference[1], tiltUp(rotation)[1], 1e-3f)
            assertEquals(sideways[0], turnRight(rotation)[0], 1e-3f)
        }
    }

    @Test
    fun aNodDoesNotTurnTheViewSideways() {
        for (rotation in rotations) {
            assertEquals(0f, tiltUp(rotation)[0], 1e-3f)
            assertEquals(0f, turnRight(rotation)[1], 1e-3f)
        }
    }
}
