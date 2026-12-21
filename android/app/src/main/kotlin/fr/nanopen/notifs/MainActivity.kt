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

    private fun text(s: Int, size: Float = 15f, bold: Boolean = false) = text(getString(s), size, bold)

    private fun text(s: String, size: Float = 15f, bold: Boolean = false) = TextView(this).apply {
        text = s
        textSize = size
        if (bold) setTypeface(typeface, Typeface.BOLD)
        setPadding(0, dp(4), 0, dp(4))
    }

    private fun heading(s: Int) = text(s, 17f, true).apply { setPadding(0, dp(16), 0, dp(4)) }

    private fun button(s: Int, go: () -> Unit) = Button(this).apply {
        setText(s)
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
        head.addView(text(R.string.intro))

        head.addView(heading(R.string.step_access))
        access = text("")
        head.addView(access)
        head.addView(button(R.string.open_setting) {
            startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
        })

        head.addView(heading(R.string.step_perm))
        perm = text("")
        head.addView(perm)
        permButton = button(R.string.allow) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                requestPermissions(arrayOf(Manifest.permission.BLUETOOTH_CONNECT), 1)
            }
        }
        head.addView(permButton)

        head.addView(heading(R.string.step_ipod))
        head.addView(text(R.string.ipod_help, 13f))
        devices = RadioGroup(this)
        head.addView(devices)
        head.addView(button(R.string.refresh) { showDevices() })

        head.addView(heading(R.string.state))
        state = text("", 15f, true)
        head.addView(state)
        head.addView(button(R.string.send_test) {
            val time = SimpleDateFormat("HH:mm", Locale.ROOT).format(Date())
            Link.start(this)
            Link.send(Proto.line("NanoPen", getString(R.string.test_title), getString(R.string.test_text), time))
        })

        head.addView(heading(R.string.apps))
        head.addView(CheckBox(this).apply {
            setText(R.string.skip_silent)
            isChecked = prefs.skipSilent
            setOnCheckedChangeListener { _, on -> prefs.skipSilent = on }
        })
        head.addView(text(R.string.apps_help, 13f))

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
        access.setText(if (on) R.string.access_ok else R.string.access_no)
        val ok = Link.permitted(this)
        perm.setText(if (ok) R.string.perm_ok else R.string.perm_no)
        permButton.visibility = if (ok) View.GONE else View.VISIBLE
    }

    @SuppressLint("MissingPermission") // Link.permitted() is checked first
    private fun showDevices() {
        devices.setOnCheckedChangeListener(null)
        devices.removeAllViews()
        val adapter = getSystemService(BluetoothManager::class.java)?.adapter
        if (adapter == null || !Link.permitted(this)) {
            devices.addView(text(R.string.need_perm, 13f))
            return
        }
        val bonded = adapter.bondedDevices.sortedBy { it.name ?: it.address }
        if (prefs.device == null) { // the first time: an iPod, if there is one
            bonded.firstOrNull { (it.name ?: "").contains("iPod", ignoreCase = true) }?.let { prefs.device = it.address }
        }
        if (bonded.isEmpty()) devices.addView(text(R.string.no_device, 13f))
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
        state.text = (Link.status ?: getString(R.string.stopped)) +
            if (n > 0) "\n" + resources.getQuantityString(R.plurals.received, n, n) else ""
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
