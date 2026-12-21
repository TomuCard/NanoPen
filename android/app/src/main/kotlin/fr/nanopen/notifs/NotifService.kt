package fr.nanopen.notifs

import android.app.Notification
import android.app.NotificationManager
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Android hands each notification of the phone to this service, once the
 * user has given the app the notification access (Settings). The ones
 * the filter keeps go to the iPod (Link).
 *
 * It also listens for the iPod's call: as its Bluetooth comes on, the iPod
 * opens a short link to the phone (btnotif's call_phone()). Android tells
 * of it (ACL_CONNECTED), and the link to the iPod is dialled at once rather
 * than at its next try, up to 2 minutes away. Likewise when the phone's
 * own Bluetooth comes on.
 */
class NotifService : NotificationListenerService() {
    private val filter by lazy { Filter(packageName) }
    private var listening = false

    private val calls = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            when (i.action) {
                BluetoothDevice.ACTION_ACL_CONNECTED -> {
                    val dev = if (Build.VERSION.SDK_INT >= 33) {
                        i.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
                    } else {
                        @Suppress("DEPRECATION")
                        i.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE)
                    }
                    if (dev != null && dev.address.equals(Prefs(c).device, ignoreCase = true)) Link.called()
                }
                BluetoothAdapter.ACTION_STATE_CHANGED ->
                    if (i.getIntExtra(BluetoothAdapter.EXTRA_STATE, -1) == BluetoothAdapter.STATE_ON) Link.wake()
            }
        }
    }

    override fun onListenerConnected() {
        Link.start(this)
        if (!listening) {
            val f = IntentFilter(BluetoothDevice.ACTION_ACL_CONNECTED).apply {
                addAction(BluetoothAdapter.ACTION_STATE_CHANGED)
            }
            // system broadcasts still come to a receiver that is not exported
            if (Build.VERSION.SDK_INT >= 33) registerReceiver(calls, f, RECEIVER_NOT_EXPORTED) else registerReceiver(calls, f)
            listening = true
        }
    }

    override fun onListenerDisconnected() {
        if (listening) {
            unregisterReceiver(calls)
            listening = false
        }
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
