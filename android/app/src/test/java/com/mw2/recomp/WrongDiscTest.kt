package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import javax.xml.parsers.DocumentBuilderFactory

/**
 * What a failed setup says first about the disc (WrongDisc): by the SHA-256
 * verdict of the images it concerns -- the supported disc's, not, or not
 * known yet -- and whether the setup failed at all, and the sentences in
 * every language the app has.
 */
class WrongDiscTest {
    private val same = DiscHash.Verdict.SAME
    private val differs = DiscHash.Verdict.DIFFERS

    @Test
    fun aDiscKnownNotToBeTheSupportedOneLeadsAFailure() {
        assertEquals(WrongDisc.Lead.UNSUPPORTED, WrongDisc.lead(failed = true, verdicts = listOf(differs), checking = false))
        // Whether or not the comparison of another image goes on.
        assertEquals(WrongDisc.Lead.UNSUPPORTED, WrongDisc.lead(failed = true, verdicts = listOf(differs), checking = true))
    }

    @Test
    fun aDiscKnownToBeTheSupportedOneIsNotBlamed() {
        assertEquals(WrongDisc.Lead.NONE, WrongDisc.lead(failed = true, verdicts = listOf(same), checking = false))
        // Another image being read does not make the one found identical doubtful.
        assertEquals(WrongDisc.Lead.NONE, WrongDisc.lead(failed = true, verdicts = listOf(same), checking = true))
    }

    @Test
    fun aComparisonStillRunningIsSaidAndNotGuessed() {
        assertEquals(WrongDisc.Lead.CHECKING, WrongDisc.lead(failed = true, verdicts = listOf(null), checking = true))
        assertEquals(WrongDisc.Lead.CHECKING, WrongDisc.lead(failed = true, verdicts = listOf(same, null), checking = true))
    }

    @Test
    fun anImageNeverComparedIsNotBlamedEither() {
        // Another layout (the size check has said so), or nothing read: no verdict and none to come.
        assertEquals(WrongDisc.Lead.NONE, WrongDisc.lead(failed = true, verdicts = listOf(null), checking = false))
        assertEquals(WrongDisc.Lead.NONE, WrongDisc.lead(failed = true, verdicts = emptyList(), checking = false))
        assertEquals(WrongDisc.Lead.NONE, WrongDisc.lead(failed = true, verdicts = emptyList(), checking = true))
    }

    @Test
    fun aSetupThatDidNotFailSaysNothing() {
        for (verdicts in listOf(listOf(differs), listOf(same), listOf(null), listOf(same, differs), emptyList())) {
            for (checking in listOf(false, true)) {
                assertEquals(WrongDisc.Lead.NONE, WrongDisc.lead(failed = false, verdicts = verdicts, checking = checking))
            }
        }
    }

    @Test
    fun theLeadGoesAboveTheTechnicalReason() {
        val technical = "This title update does not apply to this disc's default.xex."
        assertEquals(technical, WrongDisc.text(null, technical))
        assertEquals("This isn't the supported disc (USA/Europe).\n\n$technical", WrongDisc.text("This isn't the supported disc (USA/Europe).", technical))
    }

    @Test
    fun onlyWhatTheDiscCanCauseIsCompared() {
        assertTrue(WrongDisc.concerns(DiscRefusal.Altered("default.xex", 5L)))
        assertTrue(WrongDisc.concerns(DiscRefusal.UnsupportedVersion("default.xex", 7L, listOf(5L))))
        assertTrue(WrongDisc.concerns(DiscRefusal.NotThisGame("default.xex is not on that disc image")))
        assertTrue(WrongDisc.concerns(DiscRefusal.Failed(IllegalStateException("x"))))
        assertFalse(WrongDisc.concerns(DiscRefusal.Unreadable(DiscRefusal.Reason.IO, java.io.IOException("card"))))
        assertFalse(WrongDisc.concerns(DiscRefusal.NoSpace(1L, java.io.IOException("ENOSPC"))))
    }

    @Test
    fun theSentencesAreInEveryLanguage() {
        val names = listOf("wrong_disc_lead", "wrong_disc_checking")
        val folders = File("src/main/res").listFiles { file -> file.name == "values" || file.name.startsWith("values-") }.orEmpty()
            .filter { File(it, "strings.xml").isFile }
        assertEquals("English and the thirteen translations", 14, folders.size)
        for (folder in folders) {
            val document = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(File(folder, "strings.xml"))
            val strings = document.getElementsByTagName("string")
            val present = (0 until strings.length).map { strings.item(it).attributes.getNamedItem("name").nodeValue }.toSet()
            val missing = names - present
            assertTrue("${folder.name} lacks $missing", missing.isEmpty())
        }
    }
}
