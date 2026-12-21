package fr.nanopen.notifs

import java.util.Locale

/**
 * What goes to the iPod, and which notifications go: plain Kotlin, no
 * Android class, so that the tests run on a PC (app/src/test).
 *
 * The iPod's side is linux/bt/btnotif.c: one JSON object a line, UTF-8,
 *   {"app":"WhatsApp","title":"Alice","text":"On part à 8 h ?","time":"14:32"}
 * It answers "ok" (kept) or "err" for each line.
 */
object Proto {
    const val APP_MAX = 40
    const val TITLE_MAX = 120
    const val TEXT_MAX = 500 // the line stays under the iPod's 4096 bytes, even escaped

    fun line(app: String, title: String, text: String, time: String): String = buildString {
        append("{\"app\":")
        str(app, APP_MAX)
        append(",\"title\":")
        str(title, TITLE_MAX)
        append(",\"text\":")
        str(text, TEXT_MAX)
        append(",\"time\":")
        str(time, 8)
        append("}\n")
    }

    /** at most max chars, without cutting an emoji's pair of chars in two */
    fun cut(s: String, max: Int): String {
        if (s.length <= max) return s
        var end = max
        if (end > 0 && Character.isHighSurrogate(s[end - 1])) end--
        return s.substring(0, end)
    }

    private fun StringBuilder.str(s: String, max: Int) {
        append('"')
        for (c in cut(s.trim(), max)) {
            when {
                c == '"' -> append("\\\"")
                c == '\\' -> append("\\\\")
                c == '\n' -> append("\\n")
                c == '\r' -> append("\\r")
                c == '\t' -> append("\\t")
                c < ' ' || c == '\u2028' || c == '\u2029' ->
                    append(String.format(Locale.ROOT, "\\u%04x", c.code))
                else -> append(c)
            }
        }
        append('"')
    }
}

/** A notification, as much as the filter needs of it. */
data class Notif(
    val pkg: String,
    val key: String,
    val title: String,
    val text: String,
    val ongoing: Boolean = false,
    val summary: Boolean = false, // a group's summary: its messages come one by one too
    val silent: Boolean = false, // no sound, no vibration on the phone
    val call: Boolean = false, // a call coming in
    val media: Boolean = false, // a music or video player's controls
)

/**
 * Which notifications go to the iPod:
 *  - not this app's own, not an app the user unticked,
 *  - not a group's summary (the messages it sums up come on their own),
 *  - not empty,
 *  - not a silent one, if the user asked so,
 *  - not an ongoing one (navigation, a download), but a call, once,
 *  - not a player's (music, video, podcast): Android shows those in its
 *    media controls, not with the notifications, and Spotify posts one
 *    at each track, twice (the title, then the artist); not marked
 *    ongoing, nor silent, they got through (21 Dec). What plays is in the
 *    iPod's Musique tile,
 *  - not the same title and text again (an app that posts its
 *    notification anew to change a detail).
 */
class Filter(private val own: String) {
    private val last = object : LinkedHashMap<String, Int>(64, 0.75f, true) {
        override fun removeEldestEntry(eldest: MutableMap.MutableEntry<String, Int>?) = size > 200
    }

    @Synchronized
    fun accept(n: Notif, blocked: Set<String>, skipSilent: Boolean): Boolean {
        if (n.pkg == own || n.pkg in blocked || n.summary || n.media) return false
        if (n.title.isBlank() && n.text.isBlank()) return false
        if (skipSilent && n.silent && !n.call) return false
        if (n.ongoing && !n.call) return false
        val h = if (n.ongoing) 0 else (n.title + "\u0000" + n.text).hashCode()
        if (last[n.key] == h) return false
        last[n.key] = h
        return true
    }

    /** the notification is gone: the next one with its key is new */
    @Synchronized
    fun forget(key: String) {
        last.remove(key)
    }
}
