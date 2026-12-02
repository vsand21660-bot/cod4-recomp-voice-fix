package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Whether a run starts on the selected driver or the player is asked first
 * (DriverGate.kt): the Mali-G57 r32p1 phones of cases C0127 and C0132, whose
 * self-test frame came out wrong and whose game started all the same.
 */
class DriverGateTest {

    private val selfTest = "fail: the test frame is wrong: the green texture came out #000000, not #00FF00;" +
        " the alpha test's kept half came out #1A334C, not #0000FF; Mali-G57 MC2 (vendor 0x13B5)"

    @Test
    fun aDriverNothingIsKnownAgainstStarts() {
        assertEquals(DriverGate.Decision.Start, DriverGate.decide(null, ""))
        assertEquals(DriverGate.Decision.Start, DriverGate.decide("ok", ""))
        assertEquals(DriverGate.Decision.Start, DriverGate.decide("good", ""))
    }

    @Test
    fun aFailedTestAsksFirstAndSaysWhy() {
        val decision = DriverGate.decide(selfTest, "")
        assertTrue(decision is DriverGate.Decision.Ask)
        assertEquals(DriverGate.failure(selfTest), (decision as DriverGate.Decision.Ask).why)
        assertTrue(decision.why.startsWith("the test frame is wrong"))
    }

    @Test
    fun theRiskIsTakenOncePerFailure() {
        val why = DriverGate.failure(selfTest)!!
        assertEquals(DriverGate.Decision.Start, DriverGate.decide(selfTest, why))
        // Another failure of the same driver is a new question.
        assertTrue(DriverGate.decide("fail: its frames were one colour for 60 s", why) is DriverGate.Decision.Ask)
        // And a player who said "the picture is fine" has a verdict that is not a failure.
        assertEquals(DriverGate.Decision.Start, DriverGate.decide("good", ""))
    }

    @Test
    fun aVerdictThatIsNotAFailureHasNoReason() {
        assertNull(DriverGate.failure(null))
        assertNull(DriverGate.failure("ok"))
        assertNull(DriverGate.failure("good"))
        assertEquals("it failed", DriverGate.failure("fail"))
        assertEquals("it failed", DriverGate.failure("fail: "))
    }

    @Test
    fun firstFramesThatLookLikeAPictureNeverUndoAFailedTest() {
        // C0138: "driver self-test system: FAILED ..." and then "driver result system: good".
        val kept = DriverGate.afterFirstFrames(selfTest)
        assertEquals(selfTest, kept)
        // So the gate asks, run after run, however many pictures the runs show.
        val again = DriverGate.afterFirstFrames(kept)
        assertTrue(DriverGate.decide(again, "") is DriverGate.Decision.Ask)
        // "Try anyway" is that very failure, taken once; the pictures that follow do not take it back or give it back.
        val why = DriverGate.failure(selfTest)!!
        assertEquals(DriverGate.Decision.Start, DriverGate.decide(DriverGate.afterFirstFrames(selfTest), why))
        // A failure the run itself found (a picture of one colour for a minute) is kept the same.
        val flat = "fail: its frames were one colour for 60 s"
        assertEquals(flat, DriverGate.afterFirstFrames(flat))
    }

    @Test
    fun aDriverNothingIsKnownAgainstIsGoodAfterItsFirstPicture() {
        assertEquals("good", DriverGate.afterFirstFrames(null))
        assertEquals("good", DriverGate.afterFirstFrames("ok"))
        assertEquals("good", DriverGate.afterFirstFrames("good"))
        assertEquals(DriverGate.Decision.Start, DriverGate.decide(DriverGate.afterFirstFrames("ok"), ""))
    }

    @Test
    fun theDialogGetsTheFirstClauseOnly() {
        assertEquals(
            "the test frame is wrong: the green texture came out #000000, not #00FF00",
            DriverGate.plain(DriverGate.failure(selfTest)!!),
        )
        assertEquals("the driver would not start", DriverGate.plain("the driver would not start"))
    }
}
