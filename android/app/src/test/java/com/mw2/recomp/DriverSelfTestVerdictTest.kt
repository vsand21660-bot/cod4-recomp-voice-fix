package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * What a self-test whose process ended says of the driver, and what it does
 * not (DriverSelfTest.parse, endOf, again, confirm).
 *
 * The AYN Thor, 3 December 2026, a first start straight after 7.7 GB of game
 * files were copied to the phone: the system's low-memory killer ended every
 * process from adj 50 up for fourteen seconds ("critical pressure and device
 * is low on memory", 85 kills, 13 GB available), six self-tests at adj 500
 * among them. The app wrote down "the test's process ended before it began",
 * "the driver crashed at making the device", "the driver crashed at
 * vkCreateInstance" and "the driver crashed at reading the frame back"
 * against six drivers that pass the test, and selected the seventh, ranked
 * last. The system's records of those ends said `LOW_MEMORY`.
 */
class DriverSelfTestVerdictTest {

    // ApplicationExitInfo's reasons, by their numbers: the constants are the platform's.
    private val exitSelf = 1
    private val signaled = 2
    private val lowMemory = 3
    private val crash = 4
    private val crashNative = 5
    private val anr = 6
    private val initializationFailure = 7
    private val permissionChange = 8
    private val excessiveResourceUsage = 9
    private val userRequested = 10
    private val userStopped = 11
    private val dependencyDied = 12
    private val other = 13
    private val freezer = 14
    private val packageStateChange = 15
    private val packageUpdated = 16

    private val killed = DriverSelfTest.End.KILLED
    private val crashed = DriverSelfTest.End.CRASHED
    private val unknown = DriverSelfTest.End.UNKNOWN
    private val forMemory = "the system's record: killed for memory"

    private val atDevice = "stage=open\ndriver=vulkan.ad07xx.so (adrenotools, vkGetInstanceProcAddr)\nstage=instance\nstage=device\n" +
        "device=Turnip Adreno (TM) 740\nvendor=0x5143\ndeviceId=0x43050A01\ndriverName=turnip Mesa driver\n" +
        "driverInfo=Mesa 26.0.0-devel (git-5ac41be677)\napi=1.4.335\n"
    private val atInstance = "stage=open\ndriver=the system's\nstage=instance\n"
    private val atPipelines = "stage=open\nstage=instance\nstage=device\ndevice=Adreno (TM) 830\nstage=shaders\nstage=pipelines\n"
    private val frame = "the test frame is wrong: the green texture came out #000000, not #00FF00"

    @Test
    fun theSystemSaysWhoseDoingAnEndWas() {
        // Inside the process: a fault in the driver, an exception, an exit of its own.
        assertEquals(crashed, DriverSelfTest.endOf(crashNative, 11))
        assertEquals(crashed, DriverSelfTest.endOf(crashNative, 6))
        assertEquals(crashed, DriverSelfTest.endOf(crash, 0))
        assertEquals(crashed, DriverSelfTest.endOf(exitSelf, 1))
        // A signal the system did not call a crash: SIGKILL is sent, never raised.
        assertEquals(killed, DriverSelfTest.endOf(signaled, 9))
        assertEquals(crashed, DriverSelfTest.endOf(signaled, 11))
        // From outside.
        for (reason in listOf(lowMemory, anr, initializationFailure, permissionChange, excessiveResourceUsage, userRequested,
            userStopped, dependencyDied, other, freezer, packageStateChange, packageUpdated)) {
            assertEquals("reason $reason", killed, DriverSelfTest.endOf(reason, 0))
        }
        // No word.
        assertEquals(unknown, DriverSelfTest.endOf(0, 0))
    }

    @Test
    fun theThorsKilledTestsAreNoVerdicts() {
        // Turnip v27.0.0-R2: nothing written.
        val before = DriverSelfTest.parse("", ended = true, end = killed, how = forMemory)
        assertFalse(before.passed)
        assertFalse(before.verdict)
        assertEquals("the test's process ended before it began ($forMemory)", before.reason)
        assertTrue(before.line().startsWith("NO VERDICT: the test's process ended before it began"))
        // Turnip v26.0.0 R8, at making the device; the phone's own, at vkCreateInstance.
        val device = DriverSelfTest.parse(atDevice, ended = true, end = killed, how = forMemory)
        assertFalse(device.verdict)
        assertEquals("the test's process was ended from outside at making the device ($forMemory)", device.reason)
        assertEquals("Turnip Adreno (TM) 740", device.device)
        assertTrue(device.line().startsWith("NO VERDICT: "))
        assertFalse(device.line().contains("FAILED"))
        val instance = DriverSelfTest.parse(atInstance, ended = true, end = killed, how = forMemory)
        assertFalse(instance.verdict)
        assertEquals("the test's process was ended from outside at vkCreateInstance ($forMemory)", instance.reason)
        // Each is asked again at once.
        for (result in listOf(before, device, instance)) assertTrue(DriverSelfTest.again(result))
    }

    @Test
    fun aProcessGoneBeforeTheDriverWasOpenedSaysNothingHoweverItEnded() {
        for (end in DriverSelfTest.End.entries) {
            val result = DriverSelfTest.parse("", ended = true, end = end)
            assertFalse("$end", result.verdict)
            assertEquals("the test's process ended before it began", result.reason)
            assertTrue(DriverSelfTest.again(result))
        }
        // Silent for the whole of the wait: the same.
        val silent = DriverSelfTest.parse("", ended = false)
        assertFalse(silent.verdict)
        assertEquals("the test did not start", silent.reason)
    }

    @Test
    fun aCrashTheSystemVouchesForFailsTheDriverAtItsStep() {
        val result = DriverSelfTest.parse(atPipelines, ended = true, end = crashed, how = "the system's record: crashed (native)")
        assertFalse(result.passed)
        assertTrue(result.verdict)
        assertEquals("the driver crashed at compiling the pipelines", result.reason)
        assertEquals("", result.diedAt)
        assertTrue(result.line().startsWith("FAILED: the driver crashed at compiling the pipelines"))
        // Not asked again: it is the answer.
        assertFalse(DriverSelfTest.again(result))
    }

    @Test
    fun aDriverThatHangsFailsAsItDid() {
        val result = DriverSelfTest.parse(atPipelines, ended = false)
        assertTrue(result.verdict)
        assertEquals("the driver hung at compiling the pipelines", result.reason)
        assertFalse(DriverSelfTest.again(result))
    }

    @Test
    fun whereTheSystemSaysNothingADeathIsTheDriversWhenItComesTwiceAtTheSameStep() {
        // Before Android 11, or no record: the failure stands, marked.
        val first = DriverSelfTest.parse(atPipelines, ended = true)
        assertTrue(first.verdict)
        assertEquals("the driver crashed at compiling the pipelines", first.reason)
        assertEquals("pipelines", first.diedAt)
        assertTrue(DriverSelfTest.again(first))
        // The same again: the driver's, as before this rule.
        val same = DriverSelfTest.confirm(first, DriverSelfTest.parse(atPipelines, ended = true))
        assertTrue(same.verdict)
        assertFalse(same.passed)
        assertEquals("the driver crashed at compiling the pipelines", same.reason)
        assertEquals("", same.diedAt)
        // At another step the second time: a kill lands anywhere, a crash does not.
        val elsewhere = DriverSelfTest.confirm(first, DriverSelfTest.parse(atInstance, ended = true))
        assertFalse(elsewhere.verdict)
        assertTrue(elsewhere.reason.startsWith("the test's process ended twice and not at the same step"))
        assertTrue(elsewhere.reason.contains("compiling the pipelines") && elsewhere.reason.contains("vkCreateInstance"))
        // Before it began, then at a step: the same.
        val after = DriverSelfTest.confirm(DriverSelfTest.parse("", ended = true), DriverSelfTest.parse(atPipelines, ended = true))
        assertFalse(after.verdict)
    }

    @Test
    fun theSecondTestsAnswerIsTheAnswer() {
        val killedFirst = DriverSelfTest.parse(atDevice, ended = true, end = killed, how = forMemory)
        val passed = DriverSelfTest.parse(atDevice + "stage=draw\nstage=compare\nresult=pass\n", ended = true)
        assertTrue(DriverSelfTest.confirm(killedFirst, passed).passed)
        assertTrue(DriverSelfTest.confirm(killedFirst, passed).verdict)
        val wrong = DriverSelfTest.parse("stage=compare\nresult=fail:$frame\n", ended = true)
        assertEquals(frame, DriverSelfTest.confirm(killedFirst, wrong).reason)
        assertTrue(DriverSelfTest.confirm(killedFirst, wrong).verdict)
        val vouched = DriverSelfTest.parse(atPipelines, ended = true, end = crashed)
        assertEquals("the driver crashed at compiling the pipelines", DriverSelfTest.confirm(killedFirst, vouched).reason)
        assertTrue(DriverSelfTest.confirm(killedFirst, vouched).verdict)
        // Killed again: still nothing.
        val again = DriverSelfTest.parse(atInstance, ended = true, end = killed, how = forMemory)
        assertFalse(DriverSelfTest.confirm(killedFirst, again).verdict)
        assertEquals(again, DriverSelfTest.confirm(killedFirst, again))
    }

    @Test
    fun aFrameThatCameOutWrongIsAVerdictHoweverTheProcessEnded() {
        // The Mali-G57 r32p1 of cases C0127 and C0132: the result line is the verdict, and the gate still asks.
        val written = DriverSelfTest.parse("stage=compare\nresult=fail:$frame\n", ended = true, end = killed, how = forMemory)
        assertTrue(written.verdict)
        assertEquals(frame, written.reason)
        assertFalse(DriverSelfTest.again(written))
        assertTrue(DriverGate.decide("fail: ${written.reason}", "") is DriverGate.Decision.Ask)
        // The frame failed and the process was ended while it drew the frame other ways.
        val variants = DriverSelfTest.parse("stage=compare\nbase=fail:$frame\nstage=variants\nvariant=pre-bind ok\n", ended = true, end = killed)
        assertTrue(variants.verdict)
        assertTrue(variants.reason.startsWith(frame))
        assertFalse(DriverSelfTest.again(variants))
    }

    @Test
    fun aKillAtTheSwapchainStageIsNotThePhonesOwnDriversPass() {
        val report = "stage=compare\ndrawing=pass\nstage=swapchain\n"
        // A crash or a hang there is not held against the phone's own driver, as before.
        val died = DriverSelfTest.parse(report, ended = true, end = crashed)
        assertEquals("the driver crashed at making a swapchain for the screen", died.swapchainFailure)
        assertTrue(DriverSelfTest.settle(died, phonesOwnDriver = true).passed)
        assertFalse(DriverSelfTest.settle(died, phonesOwnDriver = false).passed)
        // The system saying nothing: the same, and a verdict once it stands as a pass.
        val unvouched = DriverSelfTest.settle(DriverSelfTest.parse(report, ended = true), phonesOwnDriver = true)
        assertTrue(unvouched.passed && unvouched.verdict)
        assertEquals("", unvouched.diedAt)
        assertFalse(DriverSelfTest.again(unvouched))
        // Ended from outside: neither a pass nor a failure of any driver.
        val ended = DriverSelfTest.parse(report, ended = true, end = killed, how = forMemory)
        assertEquals("", ended.swapchainFailure)
        assertFalse(DriverSelfTest.settle(ended, phonesOwnDriver = true).passed)
        assertFalse(DriverSelfTest.settle(ended, phonesOwnDriver = true).verdict)
        assertFalse(DriverSelfTest.settle(ended, phonesOwnDriver = false).verdict)
    }

    @Test
    fun aTestThatCouldNotBeStartedWaitsForTheNextStart() {
        val result = DriverSelfTest.Result(false, "${DriverSelfTest.NOT_STARTED} (the app is in the background)", verdict = false)
        assertFalse(DriverSelfTest.again(result))
        assertTrue(result.line().startsWith("NO VERDICT: "))
    }

    @Test
    fun aPassIsNeverAskedAgain() {
        val passed = DriverSelfTest.parse("result=pass\n", ended = true, end = killed)
        assertTrue(passed.passed && passed.verdict)
        assertFalse(DriverSelfTest.again(passed))
        assertEquals("passed", passed.line())
    }

    @Test
    fun aDriverWithoutAVerdictIsTestedAgainAtTheNextStartsAndNotForEver() {
        assertTrue(DriverSelfTest.testedAgainAfter(1))
        assertTrue(DriverSelfTest.testedAgainAfter(DriverSelfTest.UNSETTLED_STARTS - 1))
        assertFalse(DriverSelfTest.testedAgainAfter(DriverSelfTest.UNSETTLED_STARTS))
        // No verdict is not a failure for the gate either: the run starts on the driver.
        assertEquals(DriverGate.Decision.Start, DriverGate.decide(null, ""))
    }
}
