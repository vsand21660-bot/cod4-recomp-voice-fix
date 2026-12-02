package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The app's own ends of its processes (SelfEnds.kt) and how the driver
 * self-test's report carries the frame drawn other ways
 * (DriverSelfTest.parse): the "signal 9" of cases C0127, C0130 and C0132 was
 * the app closing the run, not the system.
 */
class SelfEndsTest {

    @Test
    fun aMarkerIsFoundForItsProcessAndMoment() {
        val ends = SelfEnds.parse(
            SelfEnds.line(22251, 1_000_000L, "the player quit the game") + "\n" +
                SelfEnds.line(22296, 1_002_000L, "the app ended its driver test") + "\n",
        )
        assertEquals("the player quit the game", SelfEnds.find(ends, 22251, 1_000_150L)?.why)
        assertEquals("the app ended its driver test", SelfEnds.find(ends, 22296, 1_002_500L)?.why)
    }

    @Test
    fun aReusedProcessNumberIsNotTheMarkers() {
        val ends = SelfEnds.parse(SelfEnds.line(5000, 1_000_000L, "x") + "\n")
        assertNull(SelfEnds.find(ends, 5000, 1_000_000L + SelfEnds.WINDOW_MS + 1))
        assertNull(SelfEnds.find(ends, 5001, 1_000_000L))
    }

    @Test
    fun aLineKeepsOneLineAndJunkIsSkipped() {
        val ends = SelfEnds.parse("junk\n" + SelfEnds.line(1, 2L, "a\tb\nc") + "\n\n1\t2\n")
        assertEquals(1, ends.size)
        assertEquals("a b c", ends[0].why)
    }

    private val frame = "the test frame is wrong: the green texture came out #000000, not #00FF00"

    @Test
    fun theFrameDrawnOtherWaysIsKeptInOrderAndSaidInTheLine() {
        val report = "device=Mali-G57 MC2\nvendor=0x13B5\nstage=draw\nstage=compare\nbase=fail:$frame\nstage=variants\n" +
            "variant=pre-bind ok\nvariant=rebind FAILED (the green texture came out #000000)\nresult=fail:$frame\n"
        val result = DriverSelfTest.parse(report, true)
        assertFalse(result.passed)
        assertEquals(frame, result.reason)
        assertEquals("pre-bind ok, rebind FAILED (the green texture came out #000000)", result.variants)
        assertTrue(result.line().contains("the frame drawn other ways: pre-bind ok, rebind FAILED"))
    }

    @Test
    fun aDriverThatDiesInAVariantKeepsTheFramesReason() {
        val cut = "stage=compare\nbase=fail:$frame\nstage=variants\nvariant=pre-bind ok\n"
        val result = DriverSelfTest.parse(cut, true)
        assertEquals("$frame; then the driver crashed at the frame drawn other ways", result.reason)
        assertEquals("pre-bind ok", result.variants)
    }

    @Test
    fun aPassingReportHasNoVariants() {
        val result = DriverSelfTest.parse("result=pass\n", true)
        assertTrue(result.passed)
        assertEquals("", result.variants)
        assertFalse(result.line().contains("other ways"))
    }
}
