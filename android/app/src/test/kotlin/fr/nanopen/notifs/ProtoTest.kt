package fr.nanopen.notifs

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ProtoTest {
    @Test
    fun aPlainLine() {
        assertEquals(
            "{\"app\":\"WhatsApp\",\"title\":\"Alice\",\"text\":\"On part à 8 h ?\",\"time\":\"14:32\"}\n",
            Proto.line("WhatsApp", "Alice", "On part à 8 h ?", "14:32"),
        )
    }

    @Test
    fun escapes() {
        val l = Proto.line("a\"b", "c\\d", "l1\nl2\r\tx\u0001\u2028y", "")
        assertEquals("{\"app\":\"a\\\"b\",\"title\":\"c\\\\d\",\"text\":\"l1\\nl2\\r\\tx\\u0001\\u2028y\",\"time\":\"\"}\n", l)
        assertEquals("one line, ended", 1, l.count { it == '\n' })
        assertTrue(l.endsWith("}\n"))
    }

    @Test
    fun emojiStayWhole() {
        val s = "ab\uD83D\uDE00" // a, b, an emoji (two chars)
        assertEquals("ab", Proto.cut(s, 3)) // not half of it
        assertEquals(s, Proto.cut(s, 4))
        assertEquals("ab", Proto.cut("abc", 2))
        assertEquals("", Proto.cut("abc", 0))
    }

    @Test
    fun lengths() {
        val l = Proto.line("x".repeat(100), "y".repeat(500), "\u0001".repeat(2000), "12:34:56:78")
        assertTrue(l.contains("\"" + "x".repeat(Proto.APP_MAX) + "\""))
        assertTrue(l.contains("\"" + "y".repeat(Proto.TITLE_MAX) + "\""))
        assertTrue(l.contains("\"12:34:56\""))
        // the worst case still fits the iPod's line (4096 bytes)
        assertTrue(l.toByteArray(Charsets.UTF_8).size < 4096)
    }

    @Test
    fun trimmed() {
        assertEquals("{\"app\":\"\",\"title\":\"T\",\"text\":\"x\",\"time\":\"\"}\n", Proto.line("", "  T ", "\nx\n", ""))
    }

    private fun n(
        key: String = "k",
        title: String = "t",
        text: String = "x",
        pkg: String = "com.app",
        ongoing: Boolean = false,
        summary: Boolean = false,
        silent: Boolean = false,
        call: Boolean = false,
        media: Boolean = false,
    ) = Notif(pkg, key, title, text, ongoing, summary, silent, call, media)

    @Test
    fun filter() {
        val f = Filter("fr.nanopen.notifs")
        assertTrue(f.accept(n(), emptySet(), true))
        assertFalse("the same again", f.accept(n(), emptySet(), true))
        assertTrue("changed", f.accept(n(text = "y"), emptySet(), true))
        assertFalse("own", f.accept(n(key = "a", pkg = "fr.nanopen.notifs"), emptySet(), true))
        assertFalse("unticked", f.accept(n(key = "b"), setOf("com.app"), true))
        assertFalse("summary", f.accept(n(key = "c", summary = true), emptySet(), true))
        assertFalse("empty", f.accept(n(key = "d", title = " ", text = ""), emptySet(), true))
        assertFalse("silent", f.accept(n(key = "e", silent = true), emptySet(), true))
        assertTrue("silent, kept", f.accept(n(key = "e", silent = true), emptySet(), false))
        assertFalse("music", f.accept(n(key = "g", ongoing = true), emptySet(), true))
        assertFalse("a player, not ongoing", f.accept(n(key = "m", media = true), emptySet(), false))
        assertFalse("a player, next track", f.accept(n(key = "m", media = true, text = "z"), emptySet(), false))
        assertTrue("a call", f.accept(n(key = "h", ongoing = true, call = true, text = "0:01"), emptySet(), true))
        assertFalse("the call, later", f.accept(n(key = "h", ongoing = true, call = true, text = "0:02"), emptySet(), true))
        f.forget("h")
        assertTrue("the next call", f.accept(n(key = "h", ongoing = true, call = true), emptySet(), true))
        f.forget("k")
        assertTrue("posted again after it went", f.accept(n(text = "y"), emptySet(), true))
    }
}
