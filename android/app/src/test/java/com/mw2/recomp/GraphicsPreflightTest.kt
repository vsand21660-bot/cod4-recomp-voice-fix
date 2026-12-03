package com.mw2.recomp

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The first screen's check (GraphicsPreflight): the one screen for a phone whose own graphics driver lacks a
 * feature the renderer requires, and the cases that must not get it. The reasons and reports are those of the
 * Galaxy A32 (Mali-G52 MC2 r26p0, Discord C0226: the player copied an 8.7 GB disc image and built the game code
 * before being told) and of the self-test's other endings (DriverSelfTest.parse).
 */
class GraphicsPreflightTest {

    private val catalog = DriverCatalog.parse(File("../drivers/catalog.json").readText())!!

    private val lacksIndexing = "this graphics chip or its driver lacks descriptor indexing, which the renderer needs"

    // What the Galaxy A32's test wrote (the player's log, C0226): the device was named, then refused.
    private val a32Report = "stage=open\ndriver=the system's libvulkan.so\nstage=instance\nstage=device\n" +
        "device=Mali-G52 MC2\nvendor=0x13B5\ndeviceId=0x74021000\ndriverName=Mali-G52 MC2\n" +
        "driverInfo=v1.r26p0-01eac0.455662e55e7c7fb95a4b1db7e7af49a8\napi=1.1.131\nresult=fail:$lacksIndexing\n"
    private val a32Gl = "Mali-G52 MC2 (ARM), OpenGL ES 3.2 v1.r26p0-01eac0.455662e55e7c7fb95a4b1db7e7af49a8; Vulkan 1.1.0 declared"

    private fun decide(own: DriverSelfTest.Result?, applies: Boolean = false, gl: String = a32Gl) = GraphicsPreflight.decide(own, applies, gl)

    private fun screen(decision: GraphicsPreflight.Decision) = (decision as? GraphicsPreflight.Decision.Screen)?.found

    // ---- a required feature missing: the screen ----------------------------------------------------

    @Test
    fun theA32GetsTheScreenWithItsChipItsDriverAndTheFeature() {
        val found = screen(decide(DriverSelfTest.parse(a32Report, ended = true)))
        assertNotNull(found)
        assertEquals("descriptor indexing", found!!.missing)
        assertEquals("Mali-G52 MC2", found.chip)
        assertEquals("Mali-G52 MC2 v1.r26p0, Vulkan 1.1.131", found.driver)
    }

    @Test
    fun everyFeatureTheRendererRefusesADeviceForIsRequired() {
        // The list vk::pipeline::CreateDevice names (pipeline.cpp, `missing`).
        for (feature in listOf(
            "Vulkan 1.1", "descriptor indexing", "dynamically indexed textures", "shader draw parameters",
            "non-uniformly indexed textures", "room for every texture in one set", "seventeen interpolators",
        )) {
            val own = DriverSelfTest.Result(false, "this graphics chip or its driver lacks $feature, which the renderer needs")
            assertEquals(feature, screen(decide(own))?.missing)
        }
    }

    @Test
    fun theWordsAreTheNativeCodesOwn() {
        // The check reads the reason the native test writes; this keeps the two from drifting apart unseen.
        val test = File("../../runtime/gpu/vulkan/selftest.cpp").readText()
        assertTrue(test.contains("\"this graphics chip or its driver lacks %s, which the renderer needs\""))
        val pipeline = File("../../runtime/gpu/vulkan/pipeline.cpp").readText()
        for (feature in listOf(
            "Vulkan 1.1", "descriptor indexing", "dynamically indexed textures", "shader draw parameters",
            "non-uniformly indexed textures", "room for every texture in one set", "seventeen interpolators",
        )) assertTrue(feature, pipeline.contains("\"$feature\""))
    }

    @Test
    fun aDeviceForcedToRefuseIsTheScreenToo() {
        // MW2_TEST_REFUSE_DEVICE=1 in a debug build (DebugOptions): the way to see the screen on a phone that has everything.
        val forced = DriverSelfTest.Result(false, "this graphics chip or its driver lacks descriptor indexing (MW2_TEST_REFUSE_DEVICE), which the renderer needs", device = "Mali-G57 MC2")
        assertEquals("descriptor indexing (MW2_TEST_REFUSE_DEVICE)", screen(decide(forced))?.missing)
    }

    @Test
    fun theChipAndDriverComeFromTheOpenGlLineWhereTheTestNeverNamedThem() {
        val found = screen(decide(DriverSelfTest.Result(false, lacksIndexing)))!!
        assertEquals("Mali-G52 MC2 (ARM)", found.chip)
        assertTrue(found.driver, found.driver.startsWith("OpenGL ES 3.2 v1.r26p0"))
    }

    @Test
    fun whatTheScreenSaysIsKeptAcrossStarts() {
        val found = GraphicsPreflight.Found("descriptor indexing", "Mali-G52 MC2", "Mali-G52 MC2 v1.r26p0, Vulkan 1.1.131")
        assertEquals(found, GraphicsPreflight.Found.decode(found.encode()))
        assertNull(GraphicsPreflight.Found.decode(""))
        assertNull(GraphicsPreflight.Found.decode("descriptor indexing\tonly two"))
        assertNull(GraphicsPreflight.Found.decode("\tchip\tdriver"))
    }

    // ---- no screen -------------------------------------------------------------------------------------

    @Test
    fun aMissingOptionalFeatureIsNoScreen() {
        // The Galaxy A32's log also said "the device does not report textureCompressionBC support": the renderer decodes
        // BC textures itself, so the driver test passes, and a passing test is no screen.
        val passedWithoutBc = DriverSelfTest.parse(
            "stage=open\nstage=instance\nstage=device\ndevice=Mali-G57 MC2\ndriverName=Mali-G57\ndriverInfo=v1.r32p1\napi=1.1.131\n" +
                "stage=draw\nstage=compare\nresult=pass\n",
            ended = true,
        )
        assertTrue(passedWithoutBc.passed)
        assertTrue(decide(passedWithoutBc) is GraphicsPreflight.Decision.None)
        // Dynamic rendering and extended dynamic state are the renderer's own fallbacks (render passes).
        assertNull(GraphicsPreflight.missingRequired("the driver has no dynamic rendering"))
        // A test that passed only drawn another way is a pass.
        val form = DriverSelfTest.parse("stage=compare\nbase=fail:the test frame is wrong: the green texture came out #000000\nform=smaller-set\nresult=pass\n", ended = true)
        assertTrue(form.passed)
        assertTrue(decide(form) is GraphicsPreflight.Decision.None)
    }

    @Test
    fun aFrameThatCameOutWrongOrNoSwapchainIsNoScreen() {
        // A feature the driver has and draws wrong (the Mali r32p1 black screen) is the driver choice's business.
        val wrong = DriverSelfTest.parse("stage=compare\nresult=fail:the test frame is wrong: the green texture came out #000000, not #00FF00\n", ended = true)
        assertTrue(decide(wrong) is GraphicsPreflight.Decision.None)
        val noSwapchain = DriverSelfTest.Result(false, "the driver has no swapchain: it cannot present to the screen")
        assertTrue(decide(noSwapchain) is GraphicsPreflight.Decision.None)
        // The phone's own driver is not failed for a swapchain on the test's window (DriverSelfTest.settle).
        val swapchain = DriverSelfTest.parse("stage=compare\ndrawing=pass\nstage=swapchain\nswapchain=fail:no swapchain\nresult=fail:no swapchain\n", ended = false)
        assertTrue(decide(DriverSelfTest.settle(swapchain, phonesOwnDriver = true)) is GraphicsPreflight.Decision.None)
    }

    @Test
    fun aTestWithNoVerdictIsNoScreen() {
        // Killed or gone before it began, crashed or hung at a step, never started: nothing is known of the driver.
        val reasons = listOf(
            DriverSelfTest.parse("", ended = true).reason,
            DriverSelfTest.parse("", ended = false).reason,
            DriverSelfTest.parse("stage=open\nstage=instance\nstage=device\nstage=shaders\nstage=pipelines\n", ended = true).reason,
            DriverSelfTest.parse("stage=open\nstage=instance\nstage=device\nstage=shaders\nstage=pipelines\n", ended = false).reason,
            "${DriverSelfTest.NOT_STARTED} (the app is not in front)",
        )
        for (reason in reasons) {
            assertNull(reason, GraphicsPreflight.missingRequired(reason))
            assertTrue(reason, decide(DriverSelfTest.Result(false, reason)) is GraphicsPreflight.Decision.None)
        }
        // The refusal is the test's own line, written before its process ends: it is a verdict however the process went.
        assertNotNull(screen(decide(DriverSelfTest.parse(a32Report, ended = false))))
        // Nothing was asked at all.
        assertTrue(decide(null) is GraphicsPreflight.Decision.None)
    }

    @Test
    fun aPhoneWithADriverOfTheAppsOwnChoosingIsNoScreen() {
        val refused = DriverSelfTest.parse(a32Report, ended = true)
        // An Adreno 616 on its 2019 stock driver lacks descriptor indexing; the bundled Turnip has it (docs/android.md).
        assertTrue(decide(refused, applies = true) is GraphicsPreflight.Decision.None)
    }

    @Test
    fun theDriverGateIsSparedOnlyForTheSameFailureAfterContinueAnyway() {
        // Continue anyway on the first screen, then Play: the gate's second dialog for the same reason is left out.
        assertTrue(GraphicsPreflight.gateSpared(lacksIndexing, continued = true))
        assertTrue(GraphicsPreflight.gateSpared("this graphics chip or its driver lacks descriptor indexing (MW2_TEST_REFUSE_DEVICE), which the renderer needs", continued = true))
        // Not told yet, or the player did not continue: the gate asks as before.
        assertTrue(!GraphicsPreflight.gateSpared(lacksIndexing, continued = false))
        // Another failure (a black frame on a Mali r32p1) is not what the screen said: it still gets its dialog.
        assertTrue(!GraphicsPreflight.gateSpared("the test frame is wrong: the green texture came out #000000, not #00FF00", continued = true))
        assertTrue(!GraphicsPreflight.gateSpared("the driver crashed at making the device", continued = true))
    }

    // ---- which chips have a driver the app can bring ------------------------------------------------------

    private fun applies(gl: String, sdk: Int, game: String = "mw3") =
        GraphicsPreflight.catalogueApplies(catalog, Gpu.parse(gl), sdk, game, gl)

    @Test
    fun theCatalogueDriversAreTheAdrenosAndNoMali() {
        // Adreno 6xx and 7xx: Turnip (bundled, or a download), on Android 10 the project's API 29 build.
        assertTrue(applies("Adreno (TM) 616 (Qualcomm), OpenGL ES 3.2 V@0502.0; Vulkan 1.1.0 declared", 30))
        assertTrue(applies("Adreno (TM) 616 (Qualcomm), OpenGL ES 3.2 V@0502.0; Vulkan 1.1.0 declared", 29))
        assertTrue(applies("Adreno (TM) 740 (Qualcomm), OpenGL ES 3.2 V@0676.42; Vulkan 1.3.0 declared", 34))
        assertTrue(applies("Adreno (TM) 830 (Qualcomm), OpenGL ES 3.2 V@0800.71; Vulkan 1.3.0 declared", 35))
        // Android 9, before any Turnip build here loads: nothing applies.
        assertTrue(!applies("Adreno (TM) 616 (Qualcomm), OpenGL ES 3.2 V@0502.0; Vulkan 1.1.0 declared", 28))
        // Mali: the PanVK entries are never the app's own choice (auto is false), so a Mali-G52 and G76 have none.
        for (chip in listOf("Mali-G52", "Mali-G76", "Mali-G57", "Mali-G615")) {
            assertTrue(chip, !applies("$chip MC2 (ARM), OpenGL ES 3.2 v1.r26p0; Vulkan 1.1.0 declared", 33))
        }
    }

    @Test
    fun theRulesForTheTwoPhonesOfTheCases() {
        // The Galaxy A32 (C0226) and the Galaxy A06 (bo3#5, Mali-G52): the screen. The K56 (Mali-G57): the same chip family
        // passes its test and so gets none, and with the switch that refuses the device it gets the screen.
        val a32 = DriverSelfTest.parse(a32Report, ended = true)
        assertTrue(decide(a32, applies = applies(a32Gl, 33)) is GraphicsPreflight.Decision.Screen)
        val k56Gl = "Mali-G57 MC2 (ARM), OpenGL ES 3.2 v1.r41p0; Vulkan 1.1.0 declared"
        val k56 = DriverSelfTest.parse("stage=open\nstage=instance\nstage=device\ndevice=Mali-G57 MC2\nstage=draw\nstage=compare\nresult=pass\n", ended = true)
        assertTrue(decide(k56, applies = applies(k56Gl, 33), gl = k56Gl) is GraphicsPreflight.Decision.None)
        val forced = DriverSelfTest.parse(
            "stage=open\nstage=instance\nstage=device\ndevice=Mali-G57 MC2\nresult=fail:this graphics chip or its driver lacks descriptor indexing (MW2_TEST_REFUSE_DEVICE), which the renderer needs\n",
            ended = true,
        )
        assertTrue(decide(forced, applies = applies(k56Gl, 33), gl = k56Gl) is GraphicsPreflight.Decision.Screen)
    }
}
