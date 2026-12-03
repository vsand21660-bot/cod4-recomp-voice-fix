package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The watch over a run's first frames (FrameWatch.kt), on looks as the
 * runtime hands them over twice a second, made up and measured (the numbers
 * of every look at 102 recordings of the five games and at the test phones'
 * own starts: no picture of any); which driver comes after one that failed;
 * what the self-test's report file says, whole or cut short; and whether a
 * crash was inside the driver.
 */
class FrameWatchTest {

    /** One look: one colour, or per thousand isolated, ground, stable; and the frame's draws. */
    private class Look(val flat: Boolean, val isolated: Int, val ground: Int, val stable: Int, val draws: Int) {
        val kind get() = FrameWatch.kind(flat, isolated, ground, stable, draws)
    }

    /** [looks] from serial [from]; returns the verdict after the last. */
    private fun feed(watch: FrameWatch, from: Int, looks: List<Look>): FrameWatch.Verdict {
        var verdict = watch.verdict
        looks.forEachIndexed { index, look ->
            verdict = watch.look(from + index, look.flat, look.isolated, look.ground, look.stable, look.draws)
        }
        return verdict
    }

    private val loading = Look(true, 0, 1000, 0, 0)       // black, nothing drawn on it
    private val black = Look(true, 0, 1000, 0, 60)        // black, with a menu's draws under it
    private val picture = Look(false, 30, 200, 28, 60)
    private val play = Look(false, 280, 60, 20, 2800)     // foliage in a turn: unlike its neighbours, no ground
    private val stars = Look(false, 160, 700, 150, 40)    // specks on black that stay where they are
    private val speckle = Look(false, 158, 587, 12, 60)   // the player's screenshot, elsewhere every look

    @Test
    fun aLookIsOneOfFourKinds() {
        assertEquals(FrameWatch.Kind.IDLE, loading.kind)
        assertEquals(FrameWatch.Kind.FLAT, black.kind)
        assertEquals(FrameWatch.Kind.PICTURE, picture.kind)
        assertEquals(FrameWatch.Kind.PICTURE, play.kind)
        assertEquals(FrameWatch.Kind.PICTURE, stars.kind)
        assertEquals(FrameWatch.Kind.SPECKLE, speckle.kind)
        // Each line itself.
        assertEquals(FrameWatch.Kind.FLAT, FrameWatch.kind(true, 0, 1000, 0, FrameWatch.DRAWS))
        assertEquals(FrameWatch.Kind.IDLE, FrameWatch.kind(true, 0, 1000, 0, FrameWatch.DRAWS - 1))
        assertEquals(FrameWatch.Kind.SPECKLE, FrameWatch.kind(false, FrameWatch.SPECKLE, FrameWatch.GROUND, FrameWatch.SPECKLE / FrameWatch.MOVED, 0))
        assertEquals(FrameWatch.Kind.PICTURE, FrameWatch.kind(false, FrameWatch.SPECKLE - 1, FrameWatch.GROUND, 0, 0))
        assertEquals(FrameWatch.Kind.PICTURE, FrameWatch.kind(false, FrameWatch.SPECKLE, FrameWatch.GROUND - 1, 0, 0))
        assertEquals(FrameWatch.Kind.PICTURE, FrameWatch.kind(false, FrameWatch.SPECKLE, FrameWatch.GROUND, FrameWatch.SPECKLE / FrameWatch.MOVED + 1, 0))
        // The first look has none before it and the runtime calls all its specks stable: never speckle.
        assertEquals(FrameWatch.Kind.PICTURE, FrameWatch.kind(false, 158, 587, 158, 60))
    }

    @Test
    fun aHealthyStartIsBlackThenAPicture() {
        val watch = FrameWatch()
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 1, List(40) { loading }))
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 41, List(5) { picture }))
        assertEquals(FrameWatch.Verdict.GOOD, feed(watch, 46, listOf(picture)))
        // Good is final: whatever comes afterwards is the game's own business.
        assertEquals(FrameWatch.Verdict.GOOD, feed(watch, 47, List(200) { speckle }))
        assertEquals(FrameWatch.Verdict.GOOD, feed(watch, 247, List(200) { black }))
    }

    @Test
    fun speckleForTwentySecondsIsNoise() {
        val watch = FrameWatch()
        // Nineteen and a half seconds of it: not yet.
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 1, List(39) { speckle }))
        assertEquals(FrameWatch.Verdict.NOISE, feed(watch, 40, listOf(speckle)))
        // A loading screen between is not judged, and does not put the verdict off for good.
        val broken = FrameWatch()
        assertEquals(FrameWatch.Verdict.WATCHING, feed(broken, 1, List(30) { speckle } + List(100) { loading }))
        assertEquals(FrameWatch.Verdict.NOISE, feed(broken, 131, List(10) { speckle }))
    }

    @Test
    fun theOddFrameThatMeasuresAsAPictureDoesNotHideSpeckle() {
        val watch = FrameWatch()
        // One look in six is a picture by the numbers, never six in a row.
        assertEquals(FrameWatch.Verdict.NOISE, feed(watch, 1, List(48) { if (it % 6 == 5) picture else speckle }))
    }

    @Test
    fun busyPlayAndSpecksThatStayAreNotNoise() {
        // Play from the first look, as busy as play gets, for three minutes.
        assertEquals(FrameWatch.Verdict.GOOD, feed(FrameWatch(), 1, List(6) { play }))
        // A starfield or a page of small print on black.
        assertEquals(FrameWatch.Verdict.GOOD, feed(FrameWatch(), 1, List(6) { stars }))
        // Speckle one look in three among pictures: never four in five.
        val mixed = FrameWatch()
        assertFalse(feed(mixed, 1, List(360) { if (it % 3 == 0) speckle else if (it % 3 == 1) picture else black }) == FrameWatch.Verdict.NOISE)
    }

    @Test
    fun oneColourForAMinuteIsFlatAndNotBefore() {
        val watch = FrameWatch()
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 1, List(119) { black }))
        assertEquals(FrameWatch.Verdict.FLAT, feed(watch, 120, listOf(black)))
        // Three minutes of a loading screen, nothing drawn: not judged at all.
        val slow = FrameWatch()
        assertEquals(FrameWatch.Verdict.WATCHING, feed(slow, 1, List(360) { loading }))
        assertEquals(FrameWatch.Verdict.GOOD, feed(slow, 361, List(6) { picture }))
        // One picture among the black: the driver can draw, and one colour is the game's.
        val once = FrameWatch()
        assertEquals(FrameWatch.Verdict.WATCHING, feed(once, 1, List(60) { black } + picture + List(300) { black }))
    }

    // C0138 (Black Ops III 0.1.3, a Mali-G57 MC2 on PanVK 27.0.0 r10), the looks the log shows: the first frame a
    // near-black clear (1 in a thousand unlike its neighbours, 994 the ground's colour, 3221 draws), then 21 looks of
    // one colour with 51 draws, then six looks "a picture" at 998 the ground's colour, brightness 0, 54 draws.
    // The app said "the run's first frames are a picture (28 looks judged: 21 one colour, 0 speckle)".
    private val c0138First = Look(false, 1, 994, 1, 3221)
    private val c0138Black = Look(true, 0, 1000, 0, 51)
    private val c0138Dark = Look(false, 0, 998, 0, 54)

    @Test
    fun aBlackFrameWithAFewLitSamplesIsOneColour() {
        assertEquals(FrameWatch.Kind.FLAT, c0138First.kind)
        assertEquals(FrameWatch.Kind.FLAT, c0138Dark.kind)
        // From ONE_COLOUR per thousand of the frame up; a loading screen's line of text (987 here) is still a picture.
        assertEquals(FrameWatch.Kind.FLAT, FrameWatch.kind(false, 0, FrameWatch.ONE_COLOUR, 0, 54))
        assertEquals(FrameWatch.Kind.PICTURE, FrameWatch.kind(false, 0, FrameWatch.ONE_COLOUR - 1, 0, 54))
        assertEquals(FrameWatch.Kind.PICTURE, FrameWatch.kind(false, 0, 987, 0, 54))
        // With nothing drawn it is a loading screen, as strict black is.
        assertEquals(FrameWatch.Kind.IDLE, FrameWatch.kind(false, 0, 998, 0, 0))
    }

    @Test
    fun theBlackScreenOfC0138IsNotAPicture() {
        val watch = FrameWatch()
        val log = listOf(c0138First) + List(21) { c0138Black } + List(6) { c0138Dark }
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 1, log))
        assertEquals("28 looks judged: 28 one colour, 0 speckle", watch.counts())
        // And it goes on: one colour for a minute is what the player is asked about, never a driver that draws.
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 29, List(91) { c0138Dark }))
        assertEquals(FrameWatch.Verdict.FLAT, feed(watch, 120, listOf(c0138Dark)))
    }

    @Test
    fun aRunOfMostlyOneColourIsNotAPictureBySixInARow() {
        // The guard on its own: 21 looks of one colour, then looks that are pictures by every number.
        val watch = FrameWatch()
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 1, List(21) { black } + List(6) { picture }))
        // It is a picture once one colour is no more than half of what was judged: 21 and 21.
        assertEquals(FrameWatch.Verdict.WATCHING, feed(watch, 28, List(14) { picture }))
        assertEquals(FrameWatch.Verdict.GOOD, feed(watch, 42, listOf(picture)))
        // A run that starts as the healthy ones do (the phones' own: one to three looks of black first) is not held up.
        assertEquals(FrameWatch.Verdict.GOOD, feed(FrameWatch(), 1, List(3) { black } + List(6) { picture }))
        // A long first load: 16 looks of one colour, the longest of any recording, then pictures: 16 more.
        val slow = FrameWatch()
        assertEquals(FrameWatch.Verdict.WATCHING, feed(slow, 1, List(16) { black } + List(15) { picture }))
        assertEquals(FrameWatch.Verdict.GOOD, feed(slow, 32, listOf(picture)))
    }

    @Test
    fun aLookIsCountedOnceAndNoneIsNothing() {
        val watch = FrameWatch()
        // No frame looked at yet (serial 0), for minutes: the black-screen watch's business, not this one's.
        repeat(300) { assertEquals(FrameWatch.Verdict.WATCHING, watch.look(0, true, 0, 1000, 0, 60)) }
        // The same look read three hundred times is one look.
        repeat(300) { assertEquals(FrameWatch.Verdict.WATCHING, watch.look(1, true, 0, 1000, 0, 60)) }
        assertEquals("1 looks judged: 1 one colour, 0 speckle", watch.counts())
    }

    @Test
    fun aMinuteOfOneColourFromAStoppedTitleIsTheTitlesNotTheDrivers() {
        // Ghosts' start that stopped in its menus' scripts on the Thor: black with draws in it twice a
        // second, and a main thread that never came round, so the quiet grows with the run.
        val stopped = FrameWatch()
        var verdict = FrameWatch.Verdict.WATCHING
        for (look in 1..FrameWatch.FLAT_LOOKS) {
            verdict = stopped.look(look, true, 0, 1000, 0, 49, quiet = look / 2)
            if (look < FrameWatch.FLAT_LOOKS) assertEquals(FrameWatch.Verdict.WATCHING, verdict)
        }
        assertEquals(FrameWatch.Verdict.STOPPED, verdict)
        // The same frames from a title that comes round every frame are the driver's to answer for.
        val alive = FrameWatch()
        assertEquals(FrameWatch.Verdict.FLAT, feed(alive, 1, List(FrameWatch.FLAT_LOOKS) { black }))
        // Half a minute is where the line is.
        val under = FrameWatch()
        repeat(FrameWatch.FLAT_LOOKS) { under.look(it + 1, true, 0, 1000, 0, 49, quiet = FrameWatch.STOPPED_SECONDS - 1) }
        assertEquals(FrameWatch.Verdict.FLAT, under.verdict)
        val at = FrameWatch()
        repeat(FrameWatch.FLAT_LOOKS) { at.look(it + 1, true, 0, 1000, 0, 49, quiet = FrameWatch.STOPPED_SECONDS) }
        assertEquals(FrameWatch.Verdict.STOPPED, at.verdict)
        // A picture stays a picture and speckle stays the driver's, however quiet the title is.
        val picturesFirst = FrameWatch()
        assertEquals(FrameWatch.Verdict.GOOD, feed(picturesFirst, 1, List(FrameWatch.GOOD_LOOKS) { picture }))
        assertEquals(FrameWatch.Verdict.GOOD, picturesFirst.look(100, true, 0, 1000, 0, 49, quiet = 600))
        val noise = FrameWatch()
        repeat(FrameWatch.NOISE_LOOKS) { noise.look(it + 1, false, 158, 587, 12, 60, quiet = 600) }
        assertEquals(FrameWatch.Verdict.NOISE, noise.verdict)
    }

    /** A fixture's recordings: a line each, `name<TAB>looks`; a look `isolated.ground.stable[.draws]` or `F[.draws]`. */
    private fun recordings(resource: String): Map<String, List<Look>> {
        val stream = javaClass.classLoader!!.getResourceAsStream(resource) ?: error("$resource is not among the test's resources")
        return stream.bufferedReader().readLines().filter { it.isNotBlank() }.associate { line ->
            val (name, looks) = line.split('\t')
            name to looks.split(' ').map { look ->
                val fields = look.split('.')
                // A screen recording does not say what was drawn: every one-colour look counts, the hard way round.
                if (fields[0] == "F") Look(true, 0, 1000, 0, fields.getOrNull(1)?.toInt() ?: FrameWatch.DRAWS)
                else Look(false, fields[0].toInt(), fields[1].toInt(), fields[2].toInt(), fields.getOrNull(3)?.toInt() ?: FrameWatch.DRAWS)
            }
        }
    }

    private fun longestRun(looks: List<Look>, of: FrameWatch.Kind): Int {
        var best = 0
        var run = 0
        for (look in looks) {
            run = if (look.kind == of) run + 1 else 0
            best = maxOf(best, run)
        }
        return best
    }

    /**
     * The recordings of real runs (tools/frame_watch_calibrate.py wrote
     * their numbers): menus, videos, loading screens, play in the five
     * games on both phones, the visual checks' labelled faults among them;
     * and the looks the runtime itself made at starts on the two phones
     * (frame_looks_phones.tsv, from logs written with MW2_PICTURE_PROBE_LOG:
     * what the presenter copies, the app's overlay not in it, with each
     * frame's draws). None is a driver that draws nothing, so wherever in
     * one the watch begins it must never accuse, and the margins the rules
     * were chosen for must hold: change a number in FrameWatch only with
     * these.
     */
    @Test
    fun noRecordingOfARealRunIsAccusedWhereverTheWatchBegins() {
        val recorded = recordings("frame_looks.tsv")
        assertTrue("the fixture has ${recorded.size} recordings", recorded.size >= 100)
        assertTrue(recorded.values.sumOf { it.size } >= 19_000)
        val measured = recordings("frame_looks_phones.tsv")
        assertTrue("the phones' fixture has ${measured.size} runs", measured.isNotEmpty())
        val all = recorded + measured
        var good = 0
        for ((name, looks) in all) {
            for (start in looks.indices) {
                val verdict = feed(FrameWatch(), 1, looks.subList(start, looks.size))
                assertFalse("$name from look $start: $verdict", verdict == FrameWatch.Verdict.NOISE || verdict == FrameWatch.Verdict.FLAT)
                if (verdict == FrameWatch.Verdict.GOOD) good++
            }
            // Speckle: the verdict wants 32 looks of 40; no recording has more than a quarter of that anywhere.
            val speckle = looks.map { if (it.kind == FrameWatch.Kind.SPECKLE) 1 else 0 }
            val worst = if (speckle.size < FrameWatch.NOISE_LOOKS) speckle.sum() else speckle.windowed(FrameWatch.NOISE_LOOKS).maxOf { it.sum() }
            assertTrue("$name: $worst speckle looks in twenty seconds", worst <= 8)
            // One colour: the verdict wants 120 looks in a row; none has 20.
            val flat = longestRun(looks, FrameWatch.Kind.FLAT)
            assertTrue("$name: one colour for $flat looks", flat < 20)
        }
        assertTrue(good > 15_000)
    }

    /** The player's screenshot (158 per thousand unlike their neighbours, 587 the ground's colour), which a recording never comes near for long. */
    @Test
    fun thePlayersScreenshotIsCaughtWhenItMovesAndNotWhenItStandsStill() {
        val moving = List(40) { Look(false, 158, 587, 158 * 158 / 1000, 60) }   // specks at random places: a sixth where one was
        assertEquals(FrameWatch.Verdict.NOISE, feed(FrameWatch(), 1, moving))
        // The same frame held: by the numbers a picture. What the watch cannot tell, it does not accuse.
        assertEquals(FrameWatch.Verdict.GOOD, feed(FrameWatch(), 1, List(40) { Look(false, 158, 587, 158, 60) }))
    }

    private fun choice(id: String, score: Int) = DriverCatalog.Choice(
        if (id == DriverCatalog.SYSTEM) null else DriverCatalog.Entry(
            id, id, "1", "turnip", "s", "https://github.com/o/r/releases/download/v/$id.zip", "", "ab".repeat(32), 1, "l.so", "MIT",
            true, 26, emptyList(), score, emptyList(), emptyList(), "",
        ),
        score, false,
    )

    @Test
    fun theNextDriverIsTheBestThatIsOnThePhone() {
        val ranked = listOf(choice("a", 100), choice("b", 80), choice("c", 60), choice("system", 40))
        assertEquals("b", DriverFallback.next(ranked, "a") { true }!!.id)
        // b is a download nobody has made: the next that is ready.
        assertEquals("c", DriverFallback.next(ranked, "a") { it.id != "b" }!!.id)
        assertEquals("system", DriverFallback.next(ranked, "a") { it.entry == null }!!.id)
        // The phone's own failed last: nothing is left.
        assertNull(DriverFallback.next(listOf(choice("system", 40)), "system") { true })
        assertNull(DriverFallback.next(emptyList(), "a") { true })
    }

    @Test
    fun theSelfTestsReportIsReadWholeOrCutShort() {
        val passed = DriverSelfTest.parse(
            "stage=open\ndriver=libvulkan_freedreno.so (adrenotools, the Android Vulkan HAL)\nstage=instance\nstage=device\n" +
                "device=Turnip Adreno (TM) 740\nvendor=0x5143\ndeviceId=0x43050A01\ndriverName=turnip Mesa driver\n" +
                "driverInfo=Mesa 27.0.0-devel\napi=1.4.335\nstage=draw\nstage=compare\nresult=pass\n",
            ended = true,
        )
        assertTrue(passed.passed)
        assertEquals("", passed.reason)
        assertEquals("Turnip Adreno (TM) 740", passed.device)
        assertEquals("0x43050A01", passed.deviceId)
        assertTrue(passed.line().startsWith("passed; Turnip Adreno (TM) 740 (vendor 0x5143 device 0x43050A01), turnip Mesa driver"))

        val refused = DriverSelfTest.parse(
            "stage=open\nstage=instance\nstage=device\ndevice=Adreno (TM) 616\n" +
                "result=fail:this graphics chip or its driver lacks descriptor indexing, which the renderer needs\n",
            ended = true,
        )
        assertFalse(refused.passed)
        assertEquals("this graphics chip or its driver lacks descriptor indexing, which the renderer needs", refused.reason)

        // The process died compiling the pipelines, or went silent there.
        val text = "stage=open\nstage=instance\nstage=device\ndevice=Adreno (TM) 830\nstage=shaders\nstage=pipelines\n"
        assertEquals("the driver crashed at compiling the pipelines", DriverSelfTest.parse(text, ended = true).reason)
        assertEquals("the driver hung at compiling the pipelines", DriverSelfTest.parse(text, ended = false).reason)
        assertFalse(DriverSelfTest.parse(text, ended = true).passed)
        // Nothing written at all.
        assertEquals("the test's process ended before it began", DriverSelfTest.parse("", ended = true).reason)
        assertEquals("the test did not start", DriverSelfTest.parse("", ended = false).reason)
        // A frame that came out wrong.
        val wrong = DriverSelfTest.parse("stage=compare\nresult=fail:the test frame is wrong: the BC1 texture came out #000000, not #00FF00\n", true)
        assertEquals("the test frame is wrong: the BC1 texture came out #000000, not #00FF00", wrong.reason)
        assertEquals("", wrong.form)
        // A driver that drew the frame and could not make the screen's swapchain (PanVK 26.3.1 on Mali, vkCreateSwapchainKHR -1000072003).
        val why = "the driver would not make a swapchain for the screen (vkCreateSwapchainKHR failed (-1000072003))"
        val noSwapchain = DriverSelfTest.parse(
            "stage=compare\ndrawing=pass\nstage=swapchain\nswapchain=fail:$why\nresult=fail:$why\n",
            ended = false,
        )
        assertFalse(noSwapchain.passed)
        assertEquals(why, noSwapchain.reason)
        assertEquals(why, noSwapchain.swapchainFailure)
        // A driver the player chose or the catalog offers is failed on it, as parsed.
        assertFalse(DriverSelfTest.settle(noSwapchain, phonesOwnDriver = false).passed)
        // The phone's own driver is not: the test's window is an ImageReader's, and the game starts on its own surface.
        // The failure stays in the result for the log and the report.
        val own = DriverSelfTest.settle(noSwapchain, phonesOwnDriver = true)
        assertTrue(own.passed)
        assertEquals("", own.reason)
        assertEquals(why, own.swapchainFailure)
        assertTrue(own.line(), own.line().startsWith("passed; the swapchain stage failed ($why)"))
        // One that went silent or died making it says where.
        val silent = "stage=open\nstage=instance\nstage=device\nstage=compare\nstage=swapchain\n"
        assertEquals("the driver crashed at making a swapchain for the screen", DriverSelfTest.parse(silent, ended = true).reason)
        assertEquals("the driver hung at making a swapchain for the screen", DriverSelfTest.parse(silent, ended = false).reason)
        // ... with the frame drawn right first, the phone's own driver still starts the game; a custom one does not.
        val diedMaking = DriverSelfTest.parse("stage=compare\ndrawing=pass\nstage=swapchain\n", ended = true)
        assertEquals("the driver crashed at making a swapchain for the screen", diedMaking.swapchainFailure)
        assertTrue(DriverSelfTest.settle(diedMaking, phonesOwnDriver = true).passed)
        assertFalse(DriverSelfTest.settle(diedMaking, phonesOwnDriver = false).passed)
        // Without "drawing=pass" the frame itself is what failed: no driver is let through.
        val frameWrong = DriverSelfTest.parse("stage=compare\nresult=fail:the test frame is wrong\n", ended = false)
        assertEquals("", frameWrong.swapchainFailure)
        assertFalse(DriverSelfTest.settle(frameWrong, phonesOwnDriver = true).passed)
        assertFalse(DriverSelfTest.settle(DriverSelfTest.parse(silent, ended = true), phonesOwnDriver = true).passed)
        // A pass through the swapchain stage says so and changes nothing.
        val whole = DriverSelfTest.parse("stage=compare\ndrawing=pass\nstage=swapchain\nswapchain=pass\nresult=pass\n", ended = false)
        assertTrue(whole.passed)
        assertEquals("", whole.swapchainFailure)
        assertEquals("passed", whole.line())
    }

    @Test
    fun aFrameDrawnRightOnlyWithTheSmallerSetPassesInThatForm() {
        // The K56 with a Mali r34p0 driver (as players' r32p1): the usual frame samples zero, the smaller set draws.
        val base = "the test frame is wrong: the green texture came out #000000, not #00FF00; " +
            "the alpha test's kept half came out #1A334C, not #0000FF"
        val report = "stage=open\nstage=compare\nbase=fail:$base\nstage=variant-pre-bind\n" +
            "variant=pre-bind FAILED (the green texture came out #000000)\nstage=variant-plain-sampler\nvariant=plain-sampler ok\n" +
            "stage=variant-smaller-set\nvariant=smaller-set ok\nform=smaller-set\nresult=pass\n"
        val saved = DriverSelfTest.parse(report, ended = true)
        assertTrue(saved.passed)
        assertEquals("smaller-set", saved.form)
        assertEquals(base, saved.usual)
        assertTrue(saved.line().startsWith("passed drawn the smaller-set way (the usual way it failed: $base)"))
        // A form without a passing result is nothing (a process that died after writing it).
        val died = DriverSelfTest.parse("base=fail:$base\nform=smaller-set\nstage=variant-x\n", ended = true)
        assertFalse(died.passed)
        assertEquals("", died.form)
    }

    @Test
    fun theDepthTestsAfterABindAreSaidWhereTheTestAskedAndNowhereElse() {
        // The K56's own driver (Mali-G57 r41p0, inside Arm's erratum 3809538): the cutout's depth is left
        // where it discards with the tests left as they were, and not with them set again.
        val bind = "left as they were: lost (#FF0000, #FF0000); set again: kept (#00FFFF, #FF0000)"
        val mali = DriverSelfTest.parse(
            "stage=open\nstage=device\ndevice=Mali-G57\nvendor=0x13B5\ndeviceId=0x90910010\ndriverName=Mali-G57\n" +
                "driverInfo=v1.r41p0-01eac0\napi=1.3.225\nstage=compare\nbind=$bind\nresult=pass\n",
            ended = true,
        )
        assertTrue(mali.passed)
        assertEquals(bind, mali.bind)
        assertEquals(
            "passed; the depth tests after a pipeline bind (a cutout's discard): $bind; " +
                "Mali-G57 (vendor 0x13B5 device 0x90910010), Mali-G57 v1.r41p0-01eac0, Vulkan 1.3.225",
            mali.line(),
        )
        // No other driver is asked, and its line is what it was.
        val adreno = DriverSelfTest.parse("stage=open\ndevice=Adreno (TM) 740\nvendor=0x5143\nresult=pass\n", ended = true)
        assertEquals("", adreno.bind)
        assertFalse(adreno.line().contains("pipeline bind"))
    }

    @Test
    fun aCrashIsTheDriversWhenItsInnermostFramesAreInADriver() {
        // The Snapdragon 8 Elite player's crash, as Tombstone.read writes a backtrace.
        val qualcomm = "    signal 11 (SIGSEGV), code 1 (SEGV_MAPERR), fault address 0x0\n    thread 1234 (pipelines):\n" +
            "      #00 pc 0000000000a1b2c3  /vendor/lib64/libllvm-qgl.so\n" +
            "      #01 pc 0000000000a1b2d4  /vendor/lib64/libllvm-qgl.so\n" +
            "      #02 pc 0000000000123456  /vendor/lib64/hw/vulkan.adreno.so\n" +
            "      #03 pc 0000000000345678  /data/app/x/lib/arm64/libaw.so (vk::pipeline::Create+120)\n"
        assertEquals("libllvm-qgl.so", DriverFallback.driverLibraryOf(qualcomm, ""))
        // An imported driver, loaded from the app's own folders under whatever name its zip gave it.
        val imported = "    thread 1 (gpu):\n      #00 pc 00000000000aaaaa  /data/user/0/com.aw.recomp/files/drivers/turnip-27.0.0-r2/vulkan.ad07xx.so\n" +
            "      #01 pc 00000000000bbbbb  /data/app/x/lib/arm64/libaw.so\n"
        assertEquals("vulkan.ad07xx.so", DriverFallback.driverLibraryOf(imported, "vulkan.ad07xx.so"))
        assertEquals("vulkan.ad07xx.so", DriverFallback.driverLibraryOf("      #00 pc 0000000000000001  /somewhere/odd/vulkan.ad07xx.so\n", "vulkan.ad07xx.so"))
        // Mesa's own name for Turnip, and Qualcomm's helper libraries.
        assertEquals("libvulkan_freedreno.so", DriverFallback.driverLibraryOf("      #00 pc 0000000000000001  /data/x/libvulkan_freedreno.so (ir3_ra+12)\n", ""))
        assertEquals("libadreno_utils.so", DriverFallback.driverLibraryOf("      #00 pc 0000000000000001  /vendor/lib64/libadreno_utils.so\n", ""))
        // The system's Vulkan loader is not a driver, nor a function of ours named after one.
        assertNull(DriverFallback.driverLibraryOf("      #00 pc 0000000000000001  /system/lib64/libvulkan.so (vulkan.adreno+1)\n", ""))
        // The game's own crash, with the driver far down the stack or not there at all.
        val ours = "    thread 9 (guest):\n" + (0 until 7).joinToString("") { "      #0$it pc 000000000000100$it  /data/app/x/lib/arm64/libaw.so (sub_8212$it+4)\n" } +
            "      #07 pc 0000000000123456  /vendor/lib64/hw/vulkan.adreno.so\n"
        assertNull(DriverFallback.driverLibraryOf(ours, ""))
        assertNull(DriverFallback.driverLibraryOf("    no signal recorded\n    (the crashing thread 5 is not in the tombstone)\n", "libvulkan_freedreno.so"))
        assertNull(DriverFallback.driverLibraryOf("", ""))
    }
}
