package fr.nanopen.notifs

import android.content.Context

/** The settings of the app's screen, kept on the phone. */
class Prefs(ctx: Context) {
    private val p = ctx.applicationContext.getSharedPreferences("nanopen", Context.MODE_PRIVATE)

    /** the iPod's Bluetooth address, or null */
    var device: String?
        get() = p.getString("device", null)
        set(v) = p.edit().putString("device", v).apply()

    var skipSilent: Boolean
        get() = p.getBoolean("skip_silent", true)
        set(v) = p.edit().putBoolean("skip_silent", v).apply()

    /** the apps unticked: their notifications stay on the phone */
    var blocked: Set<String>
        get() = p.getStringSet("blocked", null)?.toSet() ?: emptySet()
        set(v) = p.edit().putStringSet("blocked", v).apply()

    /** the apps seen posting a notification, for the list (some have no icon in the launcher) */
    var seen: Set<String>
        get() = p.getStringSet("seen", null)?.toSet() ?: emptySet()
        set(v) = p.edit().putStringSet("seen", v).apply()
}
