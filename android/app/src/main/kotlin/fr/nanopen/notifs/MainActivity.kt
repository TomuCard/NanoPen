package fr.nanopen.notifs

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.bluetooth.BluetoothManager
import android.content.ComponentName
import android.content.Intent
import android.graphics.Typeface
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.view.View
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.CheckBox
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.TextView
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * The app's one screen: the three things to set up (notification access,
 * Bluetooth permission, which iPod), the link's state, a test, and the
 * list of apps whose notifications go to the iPod.
 */
class MainActivity : Activity() {
    private lateinit var prefs: Prefs
    private lateinit var list: ListView
    private lateinit var access: TextView
    private lateinit var perm: TextView
    private lateinit var permButton: Button
    private lateinit var devices: RadioGroup
    private lateinit var state: TextView
    private var apps = listOf<Pair<String, String>>() // package, name
    private val handler = Handler(Looper.getMainLooper())
    private val tick = object : Runnable {
        override fun run() {
            showState()
            handler.postDelayed(this, 1000)
        }
    }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()

    private fun text(s: String, size: Float = 15f, bold: Boolean = false) = TextView(this).apply {
        text = s
        textSize = size
        if (bold) setTypeface(typeface, Typeface.BOLD)
        setPadding(0, dp(4), 0, dp(4))
    }

    private fun heading(s: String) = text(s, 17f, true).apply { setPadding(0, dp(16), 0, dp(4)) }

    private fun button(s: String, go: () -> Unit) = Button(this).apply {
        text = s
        isAllCaps = false
        setOnClickListener { go() }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = Prefs(this)
        val head = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(8), dp(16), dp(8))
        }
        head.addView(text("Les notifications de ce téléphone s'affichent sur l'iPod nano (NanoPen, Linux), " +
            "par Bluetooth."))

        head.addView(heading("1. Accès aux notifications"))
        access = text("")
        head.addView(access)
        head.addView(button("Ouvrir le réglage") {
            startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
        })

        head.addView(heading("2. Permission Bluetooth"))
        perm = text("")
        head.addView(perm)
        permButton = button("Autoriser") {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                requestPermissions(arrayOf(Manifest.permission.BLUETOOTH_CONNECT), 1)
            }
        }
        head.addView(permButton)

        head.addView(heading("3. L'iPod"))
        head.addView(text("Les appareils associés à ce téléphone. Associe d'abord l'iPod (Bluetooth du " +
            "téléphone, pendant que la tuile Musique de l'iPod est ouverte), puis choisis-le ici.", 13f))
        devices = RadioGroup(this)
        head.addView(devices)
        head.addView(button("Actualiser la liste") { showDevices() })

        head.addView(heading("État"))
        state = text("", 15f, true)
        head.addView(state)
        head.addView(button("Envoyer une notification d'essai") {
            val time = SimpleDateFormat("HH:mm", Locale.ROOT).format(Date())
            Link.start(this)
            Link.send(Proto.line("NanoPen", "Essai", "Si tu lis ceci sur l'iPod, tout marche. \uD83C\uDF89", time))
        })

        head.addView(heading("Applis"))
        head.addView(CheckBox(this).apply {
            text = "Ignorer les notifications silencieuses"
            isChecked = prefs.skipSilent
            setOnCheckedChangeListener { _, on -> prefs.skipSilent = on }
        })
        head.addView(text("Décoche une appli pour que ses notifications restent sur le téléphone.", 13f))

        list = ListView(this).apply {
            addHeaderView(head, null, false)
            choiceMode = ListView.CHOICE_MODE_MULTIPLE
            setOnItemClickListener { _, _, pos, _ ->
                val k = pos - headerViewsCount
                if (k in apps.indices) {
                    val pkg = apps[k].first
                    prefs.blocked = if (isItemChecked(pos)) prefs.blocked - pkg else prefs.blocked + pkg
                }
            }
        }
        setContentView(list)
        loadApps()
    }

    override fun onResume() {
        super.onResume()
        showAccess()
        showDevices()
        Link.start(this)
        handler.post(tick)
    }

    override fun onPause() {
        super.onPause()
        handler.removeCallbacks(tick)
    }

    override fun onRequestPermissionsResult(code: Int, permissions: Array<out String>, results: IntArray) {
        super.onRequestPermissionsResult(code, permissions, results)
        showAccess()
        showDevices()
        Link.wake()
    }

    private fun showAccess() {
        val me = ComponentName(this, NotifService::class.java).flattenToString()
        val on = Settings.Secure.getString(contentResolver, "enabled_notification_listeners")
            ?.split(':')?.contains(me) == true
        access.text = if (on) "✔ Accordé." else "✘ Pas encore : ouvre le réglage, active « NanoPen Notifs »."
        val ok = Link.permitted(this)
        perm.text = if (ok) "✔ Accordée." else "✘ Pas encore : « Appareils à proximité », pour parler à l'iPod."
        permButton.visibility = if (ok) View.GONE else View.VISIBLE
    }

    @SuppressLint("MissingPermission") // Link.permitted() is checked first
    private fun showDevices() {
        devices.setOnCheckedChangeListener(null)
        devices.removeAllViews()
        val adapter = getSystemService(BluetoothManager::class.java)?.adapter
        if (adapter == null || !Link.permitted(this)) {
            devices.addView(text("(accorde d'abord la permission Bluetooth)", 13f))
            return
        }
        val bonded = adapter.bondedDevices.sortedBy { it.name ?: it.address }
        if (prefs.device == null) { // the first time: an iPod, if there is one
            bonded.firstOrNull { (it.name ?: "").contains("iPod", ignoreCase = true) }?.let { prefs.device = it.address }
        }
        if (bonded.isEmpty()) devices.addView(text("(aucun appareil associé)", 13f))
        for (d in bonded) {
            val b = RadioButton(this).apply {
                id = View.generateViewId()
                text = "${d.name ?: "?"}  (${d.address})"
                tag = d.address
            }
            devices.addView(b)
            if (d.address == prefs.device) devices.check(b.id)
        }
        devices.setOnCheckedChangeListener { g, id ->
            val addr = g.findViewById<RadioButton>(id)?.tag as? String ?: return@setOnCheckedChangeListener
            if (addr != prefs.device) {
                prefs.device = addr
                Link.reconnect()
            }
        }
    }

    private fun showState() {
        val n = Link.received
        state.text = Link.status + if (n > 0) "\n$n notification(s) reçue(s) par l'iPod." else ""
    }

    /** the apps of the launcher, and the others seen posting: by name */
    private fun loadApps() {
        Thread {
            val pm = packageManager
            val launcher = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
            @Suppress("DEPRECATION")
            val pkgs = (pm.queryIntentActivities(launcher, 0).map { it.activityInfo.packageName } + prefs.seen)
                .distinct().filter { it != packageName }
            val found = pkgs.map { it to NotifService.label(this, it) }.sortedBy { it.second.lowercase() }
            runOnUiThread {
                apps = found
                list.adapter = ArrayAdapter(this, android.R.layout.simple_list_item_multiple_choice, found.map { it.second })
                val blocked = prefs.blocked
                found.forEachIndexed { k, (pkg, _) -> list.setItemChecked(k + list.headerViewsCount, pkg !in blocked) }
            }
        }.start()
    }
}
