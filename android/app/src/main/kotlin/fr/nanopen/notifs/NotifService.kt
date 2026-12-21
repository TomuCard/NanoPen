package fr.nanopen.notifs

import android.app.Notification
import android.app.NotificationManager
import android.content.Context
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Android hands each notification of the phone to this service, once the
 * user has given the app the notification access (Settings). The ones
 * the filter keeps go to the iPod (Link).
 */
class NotifService : NotificationListenerService() {
    private val filter by lazy { Filter(packageName) }

    override fun onListenerConnected() {
        Link.start(this)
    }

    override fun onNotificationPosted(sbn: StatusBarNotification, rankingMap: RankingMap) {
        val n = sbn.notification ?: return
        val x = n.extras
        val title = x.getCharSequence(Notification.EXTRA_TITLE)?.toString() ?: ""
        val text = (x.getCharSequence(Notification.EXTRA_BIG_TEXT) ?: x.getCharSequence(Notification.EXTRA_TEXT))
            ?.toString()
            ?: x.getCharSequenceArray(Notification.EXTRA_TEXT_LINES)?.joinToString(" / ")
            ?: ""
        val r = Ranking()
        val silent = rankingMap.getRanking(sbn.key, r) && r.importance <= NotificationManager.IMPORTANCE_LOW
        val info = Notif(
            pkg = sbn.packageName,
            key = sbn.key,
            title = title,
            text = text,
            ongoing = sbn.isOngoing,
            summary = n.flags and Notification.FLAG_GROUP_SUMMARY != 0,
            silent = silent,
            call = n.category == Notification.CATEGORY_CALL,
            media = isMedia(n),
        )
        val prefs = Prefs(this)
        if (sbn.packageName !in prefs.seen && sbn.packageName != packageName) prefs.seen = prefs.seen + sbn.packageName
        if (!filter.accept(info, prefs.blocked, prefs.skipSilent)) return
        val time = SimpleDateFormat("HH:mm", Locale.ROOT).format(Date(sbn.postTime))
        Link.start(this)
        Link.send(Proto.line(label(this, sbn.packageName), title, text, time))
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        filter.forget(sbn.key)
    }

    companion object {
        /** a player's controls: it has a media session, or the media style,
         * or says it is one (category "transport") */
        fun isMedia(n: Notification): Boolean =
            n.extras.containsKey(Notification.EXTRA_MEDIA_SESSION) ||
                n.extras.getString(Notification.EXTRA_TEMPLATE)?.contains("MediaStyle") == true ||
                n.category == Notification.CATEGORY_TRANSPORT

        /** an app's name, else its package's */
        fun label(c: Context, pkg: String): String = try {
            c.packageManager.getApplicationLabel(c.packageManager.getApplicationInfo(pkg, 0)).toString()
        } catch (_: Exception) {
            pkg.substringAfterLast('.')
        }
    }
}
