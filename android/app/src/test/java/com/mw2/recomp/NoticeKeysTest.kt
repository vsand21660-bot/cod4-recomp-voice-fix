package com.mw2.recomp

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * The notice a Mali's renderer asks for while it stands still for a level's
 * pipelines (runtime/gpu/vulkan/miss_budget.h) is a key the app says in the
 * player's language, and the key in the runtime's source is the one here.
 */
class NoticeKeysTest {

    @Test
    fun theRuntimesKeyIsTheAppsKey() {
        val source = File("../../runtime/gpu/vulkan/miss_budget.h")
        assertTrue("${source.absolutePath} is not there", source.isFile)
        val key = Regex("""kNotice\s*=\s*"([^"]+)"""").find(source.readText())?.groupValues?.get(1)
        assertEquals(NoticeKeys.PREPARING_GRAPHICS, key)
    }

    @Test
    fun aKeyNamesAStringAndATextNamesNone() {
        assertNotNull(NoticeKeys.resource(NoticeKeys.PREPARING_GRAPHICS))
        assertNull(NoticeKeys.resource("Sign in to Xbox LIVE to play online"))
        assertNull(NoticeKeys.resource(""))
        assertNull(NoticeKeys.resource("notice:no_such_thing"))
    }

    @Test
    fun theStringIsInEveryLanguage() {
        val res = File("src/main/res")
        val english = File(res, "values/strings.xml").readText()
        assertTrue(english.contains("name=\"notice_preparing_graphics\""))
        val translations = res.listFiles { f -> f.isDirectory && f.name.startsWith("values-") && File(f, "strings.xml").isFile }.orEmpty()
        assertTrue("the 13 languages are not under ${res.absolutePath}", translations.size >= 13)
        for (folder in translations) {
            assertTrue(
                "${folder.name} has no notice_preparing_graphics",
                File(folder, "strings.xml").readText().contains("name=\"notice_preparing_graphics\""),
            )
        }
    }
}
