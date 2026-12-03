package com.mw2.recomp

import java.io.File
import java.util.Locale

/**
 * A title's achievements as the runtime keeps them in the game folder's
 * achievements/ (runtime/achievement_store.h, docs/achievements.md): the
 * rexglue runtime's own two files, which PortZone lists a port's achievements
 * from as well.
 *
 *   <TitleID>.toml  what the player has earned: [unlocked.<id>] with filetime,
 *                   when, as a Windows FILETIME
 *   names.toml      every achievement of the title, which the game writes at
 *                   each start from the player's own disc: id, gamerscore,
 *                   flags, icon, and label_, description_ and locked_ in each
 *                   language the game has
 *   <id>.png        its picture
 *
 * Read for the Achievements screen and for the popup's texts, in the player's
 * language where the game has it, else in English.
 */
object Achievements {
    /** XACHIEVEMENT_DETAILS_SHOWUNACHIEVED: listed before it is earned. One without it is secret. */
    const val SHOW_UNACHIEVED = 0x8L

    data class Achievement(
        val id: Int,
        val gamerscore: Int,
        val secret: Boolean,
        val name: String,
        /** What it asks, as the game says it once it is earned. */
        val description: String,
        /** What the game says of it before. */
        val locked: String,
        val icon: File?,
        /** When it was earned, in Unix milliseconds (0: when is not known); null while it is not. */
        val earnedAt: Long?,
    ) {
        val earned: Boolean get() = earnedAt != null
    }

    /** The earned ones first, the newest first, then the rest in the game's order. */
    class Listing(val achievements: List<Achievement>) {
        val earned: Int = achievements.count { it.earned }
        val gamerscore: Int = achievements.filter { it.earned }.sumOf { it.gamerscore }
        val totalGamerscore: Int = achievements.sumOf { it.gamerscore }
    }

    /**
     * How one achievement reads on a list. One that is secret and not earned
     * says nothing of itself (not its name, not what it asks, not its
     * picture), as the console's list does; one not earned yet is dimmed and
     * says what the game says of it before.
     */
    class Presented(val name: String, val description: String, val iconShown: Boolean, val dimmed: Boolean)

    fun present(a: Achievement, secretName: String, secretHint: String): Presented = when {
        a.earned -> Presented(a.name, a.description.ifEmpty { a.locked }, iconShown = true, dimmed = false)
        a.secret -> Presented(secretName, secretHint, iconShown = false, dimmed = true)
        else -> Presented(a.name, a.locked.ifEmpty { a.description }, iconShown = true, dimmed = true)
    }

    /**
     * The earned ones first, the newest first (one earned at a time not
     * known after those that have one), then the rest in the order they came
     * in, which is the game's.
     */
    fun sorted(all: List<Achievement>): List<Achievement> =
        all.sortedWith(compareByDescending<Achievement> { it.earned }.thenByDescending { it.earnedAt ?: 0L })

    fun folder(gameDirectory: String): File = File(gameDirectory, "achievements")

    /**
     * The language names.toml keys its texts by for [locale], as the console
     * names its own: one the console had none of (Arabic, Indonesian, Turkish)
     * is English.
     */
    fun language(locale: Locale): String = when (locale.language) {
        "ja" -> "japanese"
        "de" -> "german"
        "fr" -> "french"
        "es" -> "spanish"
        "it" -> "italian"
        "ko" -> "korean"
        "pt" -> "portuguese"
        "pl" -> "polish"
        "ru" -> "russian"
        "zh" -> if (locale.script == "Hant" || locale.country in setOf("TW", "HK", "MO")) "tchinese" else "schinese"
        else -> "english"
    }

    /** A Windows FILETIME (100 ns steps since 1601) in Unix milliseconds; 0 for one not known. */
    fun millisOf(filetime: Long): Long = if (filetime <= 0) 0 else filetime / 10_000 - 11_644_473_600_000L

    /** When it was earned for a row, in the player's own format; empty for a time not known. */
    fun dateText(millis: Long, locale: Locale): String =
        if (millis <= 0) "" else java.text.DateFormat.getDateTimeInstance(java.text.DateFormat.MEDIUM, java.text.DateFormat.SHORT, locale).format(java.util.Date(millis))

    /**
     * What [folder] holds, its texts in [language]: null while there is no
     * names.toml (the game has not started since it was put there) or it is
     * not readable. An empty listing is a game whose disc lists none.
     */
    fun read(folder: File, titleId: Long, language: String): Listing? {
        val namesText = try {
            File(folder, "names.toml").readText()
        } catch (_: Exception) {
            return null
        }
        return build(folder, titleId, language, namesText) { title ->
            try {
                File(folder, "$title.toml").readText()
            } catch (_: Exception) {
                null
            }
        }
    }

    /**
     * The listing names.toml's text says, with [unlocks] giving the unlock
     * file's text for the title id names.toml names (null: none yet).
     * Null when the text is not a whole names.toml.
     */
    fun build(folder: File, titleId: Long, language: String, namesText: String, unlocks: (String) -> String?): Listing? {
        val names = try {
            Toml.parse(namesText)
        } catch (_: Exception) {
            return null
        }
        val title = (names["title_id"] as? String)?.takeIf { it.isNotEmpty() && it.all { c -> c.isLetterOrDigit() } }
            ?: String.format(Locale.ROOT, "%08X", titleId)
        val earned = unlocks(title)?.let { earned(it) }.orEmpty()
        val all = (names["achievements"] as? List<*>).orEmpty().mapNotNull { node ->
            val entry = node as? Map<*, *> ?: return@mapNotNull null
            val id = (entry["id"] as? Long)?.toInt()?.takeIf { it > 0 } ?: return@mapNotNull null
            val icon = (entry["icon"] as? String)?.takeIf { it.isNotEmpty() && !it.contains('/') && !it.contains('\\') }
            Achievement(
                id = id,
                gamerscore = (entry["gamerscore"] as? Long)?.toInt() ?: 0,
                secret = ((entry["flags"] as? Long) ?: SHOW_UNACHIEVED) and SHOW_UNACHIEVED == 0L,
                name = text(entry, "label", language),
                description = text(entry, "description", language),
                locked = text(entry, "locked", language),
                icon = icon?.let { File(folder, it) },
                earnedAt = earned[id]?.let { millisOf(it) },
            )
        }
        return Listing(sorted(all))
    }

    /** One achievement of [folder] by its id, in [language], or null. */
    fun find(folder: File, titleId: Long, language: String, id: Int): Achievement? =
        read(folder, titleId, language)?.achievements?.firstOrNull { it.id == id }

    /** id to FILETIME (0 when it is not known), from the unlock file's text: both of rexglue's forms. */
    fun earned(text: String): Map<Int, Long> {
        val document = try {
            Toml.parse(text)
        } catch (_: Exception) {
            return emptyMap()
        }
        val out = LinkedHashMap<Int, Long>()
        when (val unlocked = document["unlocked"]) {
            is Map<*, *> -> for ((key, value) in unlocked) {
                val id = (key as? String)?.toIntOrNull()?.takeIf { it > 0 } ?: continue
                out[id] = ((value as? Map<*, *>)?.get("filetime") as? Long) ?: 0L
            }
            is List<*> -> for (value in unlocked) {
                val id = (value as? Long)?.toInt()?.takeIf { it > 0 } ?: continue
                out[id] = 0L
            }
        }
        return out
    }

    /** [field] in [language], else in English, else in any language the entry has. */
    private fun text(entry: Map<*, *>, field: String, language: String): String {
        for (each in listOf(language, "english")) {
            (entry["${field}_$each"] as? String)?.takeIf { it.isNotEmpty() }?.let { return it }
        }
        for ((key, value) in entry) {
            if ((key as? String)?.startsWith("${field}_") == true) (value as? String)?.takeIf { it.isNotEmpty() }?.let { return it }
        }
        return ""
    }
}

/**
 * The part of TOML the achievement files are written in: tables and arrays
 * of tables with dotted or quoted names, and keys whose values are strings
 * (both kinds, with their escapes), integers, booleans, arrays and inline
 * tables. A document is maps of key to value: String, Long, Boolean, Double,
 * List and Map; an array of tables is a List of Maps. Anything else, or a
 * file cut short, is a [Toml.Error]: a file not whole is not read at all.
 */
object Toml {
    class Error(message: String) : Exception(message)

    fun parse(text: String): Map<String, Any?> = Parser(text).document()

    private class Parser(private val s: String) {
        private var i = 0
        private val root = LinkedHashMap<String, Any?>()

        fun document(): Map<String, Any?> {
            var table: MutableMap<String, Any?> = root
            while (true) {
                blank(newlines = true)
                if (i >= s.length) return root
                if (s.startsWith("[[", i)) {
                    i += 2
                    val path = key()
                    expect("]]")
                    val parent = tableAt(path.dropLast(1))
                    val list = when (val there = parent[path.last()]) {
                        null -> ArrayList<Any?>().also { parent[path.last()] = it }
                        is MutableList<*> -> there
                        else -> throw Error("${path.joinToString(".")} is not an array of tables")
                    }
                    @Suppress("UNCHECKED_CAST")
                    val entry = LinkedHashMap<String, Any?>().also { (list as MutableList<Any?>).add(it) }
                    table = entry
                } else if (s[i] == '[') {
                    i++
                    val path = key()
                    expect("]")
                    table = tableAt(path)
                } else {
                    val path = key()
                    blank(newlines = false)
                    expect("=")
                    blank(newlines = false)
                    val value = value()
                    val parent = tableIn(table, path.dropLast(1))
                    if (parent.containsKey(path.last())) throw Error("${path.joinToString(".")} is given twice")
                    parent[path.last()] = value
                }
                endOfLine()
            }
        }

        /** The table at [path] from the root, made where it is not; the last entry of an array of tables. */
        private fun tableAt(path: List<String>): MutableMap<String, Any?> = tableIn(root, path)

        @Suppress("UNCHECKED_CAST")
        private fun tableIn(from: MutableMap<String, Any?>, path: List<String>): MutableMap<String, Any?> {
            var table = from
            for (name in path) {
                table = when (val there = table[name]) {
                    null -> LinkedHashMap<String, Any?>().also { table[name] = it }
                    is MutableMap<*, *> -> there as MutableMap<String, Any?>
                    is MutableList<*> -> (there.lastOrNull() as? MutableMap<String, Any?>) ?: throw Error("$name is not a table")
                    else -> throw Error("$name is not a table")
                }
            }
            return table
        }

        private fun key(): List<String> {
            val parts = ArrayList<String>()
            while (true) {
                blank(newlines = false)
                if (i >= s.length) throw Error("a key is cut short")
                parts += when (s[i]) {
                    '"' -> basic()
                    '\'' -> literal()
                    else -> {
                        val start = i
                        while (i < s.length && (s[i].isLetterOrDigit() || s[i] == '_' || s[i] == '-')) i++
                        if (i == start) throw Error("a key is expected at ${line()}")
                        s.substring(start, i)
                    }
                }
                blank(newlines = false)
                if (i < s.length && s[i] == '.') i++ else return parts
            }
        }

        private fun value(): Any? {
            if (i >= s.length) throw Error("a value is cut short")
            return when (val c = s[i]) {
                '"' -> basic()
                '\'' -> literal()
                '[' -> array()
                '{' -> inline()
                't', 'f' -> when {
                    s.startsWith("true", i) -> { i += 4; true }
                    s.startsWith("false", i) -> { i += 5; false }
                    else -> throw Error("not a value at ${line()}")
                }
                else -> if (c == '+' || c == '-' || c.isDigit()) number() else throw Error("not a value at ${line()}")
            }
        }

        private fun number(): Any {
            val start = i
            while (i < s.length && (s[i].isLetterOrDigit() || s[i] in "+-._")) i++
            val text = s.substring(start, i).replace("_", "")
            return text.toLongOrNull() ?: text.toDoubleOrNull() ?: throw Error("not a number: $text")
        }

        private fun array(): List<Any?> {
            expect("[")
            val list = ArrayList<Any?>()
            while (true) {
                blank(newlines = true)
                if (i >= s.length) throw Error("an array is cut short")
                if (s[i] == ']') { i++; return list }
                list += value()
                blank(newlines = true)
                if (i < s.length && s[i] == ',') i++ else if (i < s.length && s[i] == ']') { i++; return list } else throw Error("an array is cut short")
            }
        }

        private fun inline(): Map<String, Any?> {
            expect("{")
            val table = LinkedHashMap<String, Any?>()
            blank(newlines = false)
            if (i < s.length && s[i] == '}') { i++; return table }
            while (true) {
                val path = key()
                expect("=")
                blank(newlines = false)
                tableIn(table, path.dropLast(1))[path.last()] = value()
                blank(newlines = false)
                if (i < s.length && s[i] == ',') i++ else { expect("}"); return table }
            }
        }

        private fun basic(): String {
            expect("\"")
            val out = StringBuilder()
            while (true) {
                if (i >= s.length || s[i] == '\n') throw Error("a string is cut short")
                val c = s[i++]
                when (c) {
                    '"' -> return out.toString()
                    '\\' -> {
                        if (i >= s.length) throw Error("a string is cut short")
                        when (val e = s[i++]) {
                            'b' -> out.append('\b')
                            't' -> out.append('\t')
                            'n' -> out.append('\n')
                            'f' -> out.append('\u000C')
                            'r' -> out.append('\r')
                            '"' -> out.append('"')
                            '\\' -> out.append('\\')
                            'u', 'U' -> {
                                val digits = if (e == 'u') 4 else 8
                                if (i + digits > s.length) throw Error("an escape is cut short")
                                val code = s.substring(i, i + digits).toIntOrNull(16) ?: throw Error("not an escape: \\$e")
                                out.appendCodePoint(code)
                                i += digits
                            }
                            else -> throw Error("not an escape: \\$e")
                        }
                    }
                    else -> out.append(c)
                }
            }
        }

        private fun literal(): String {
            expect("'")
            val end = s.indexOf('\'', i)
            if (end < 0 || s.indexOf('\n', i).let { it in 0 until end }) throw Error("a string is cut short")
            return s.substring(i, end).also { i = end + 1 }
        }

        /** Spaces and tabs, and with [newlines] line ends and comments. */
        private fun blank(newlines: Boolean) {
            while (i < s.length) {
                when {
                    s[i] == ' ' || s[i] == '\t' -> i++
                    newlines && (s[i] == '\n' || s[i] == '\r') -> i++
                    newlines && s[i] == '#' -> while (i < s.length && s[i] != '\n') i++
                    else -> return
                }
            }
        }

        /** What may follow a line's statement: spaces, a comment, the end of the line or of the file. */
        private fun endOfLine() {
            blank(newlines = false)
            if (i < s.length && s[i] == '#') while (i < s.length && s[i] != '\n') i++
            if (i < s.length && s[i] == '\r') i++
            if (i < s.length && s[i] != '\n') throw Error("more on a line than one statement at ${line()}")
        }

        private fun expect(text: String) {
            if (!s.startsWith(text, i)) throw Error("$text is expected at ${line()}")
            i += text.length
        }

        private fun line(): String = "line ${s.substring(0, i.coerceAtMost(s.length)).count { it == '\n' } + 1}"
    }
}
