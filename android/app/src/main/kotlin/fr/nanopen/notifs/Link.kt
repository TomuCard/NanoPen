package fr.nanopen.notifs

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothSocket
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import java.io.IOException
import java.util.UUID
import java.util.concurrent.LinkedBlockingDeque

/**
 * The link to the iPod: an RFCOMM connection (a Bluetooth serial port) to
 * the service btnotif announces, found by its UUID. One thread keeps it
 * open, sends the lines waiting in the queue, and dials again when it
 * breaks: after 5 s, then 10, 20... up to 2 minutes, or at once when a
 * notification comes, or when the iPod calls (called()). A line sent but not answered "ok" goes again on the
 * next connection. At most 20 lines wait (the iPod keeps 20).
 */
@SuppressLint("StaticFieldLeak") // ctx: the application's context, not an activity's
object Link {
    val SERVICE: UUID = UUID.fromString("50f43fba-829d-48c2-b8e3-89b2e362d6cf")
    private const val QUEUE_MAX = 20
    private const val RETRY_MIN = 5_000L
    private const val RETRY_MAX = 120_000L
    private const val CALL_QUIET = 10_000L
    private val END = String(charArrayOf('\u0000')) // tells the writer the link is over

    private val queue = LinkedBlockingDeque<String>()
    private val inflight = ArrayDeque<String>() // sent, not answered yet
    private val lock = Object()
    private var woken = false // guarded by lock
    private var thread: Thread? = null
    private lateinit var ctx: Context

    /** the link's state, in the phone's language; null: not started */
    @Volatile var status: String? = null
        private set
    @Volatile var received = 0 // lines the iPod answered "ok" to, since the app started
        private set
    @Volatile private var socket: BluetoothSocket? = null
    @Volatile private var dialing = false // from the dial to the link's end
    @Volatile private var dialEnd = 0L // when the last one ended

    @Synchronized
    fun start(context: Context) {
        ctx = context.applicationContext
        if (thread?.isAlive == true) return
        thread = Thread({ loop() }, "nanopen-link").also {
            it.isDaemon = true
            it.start()
        }
    }

    fun send(line: String) {
        synchronized(queue) {
            while (queue.size >= QUEUE_MAX) queue.pollFirst()
            queue.offerLast(line)
        }
        wake()
    }

    /** try now rather than after the pause */
    fun wake() = synchronized(lock) {
        woken = true
        lock.notifyAll()
    }

    /**
     * Android saw a link to the iPod come up: the iPod calling (it does as
     * its Bluetooth comes on), so dial now. Our own dialling brings one up
     * too: not while it lasts nor just after (CALL_QUIET), or each failed
     * try would start the next one at once.
     */
    fun called() {
        if (dialing || System.currentTimeMillis() - dialEnd < CALL_QUIET) return
        wake()
    }

    /** another iPod chosen: drop the link, the next one goes to it */
    fun reconnect() {
        try {
            socket?.close()
        } catch (_: IOException) {
        }
        wake()
    }

    fun permitted(c: Context) = Build.VERSION.SDK_INT < Build.VERSION_CODES.S ||
        c.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED

    private fun pause(ms: Long) = synchronized(lock) {
        val end = System.currentTimeMillis() + ms
        while (!woken) {
            val left = end - System.currentTimeMillis()
            if (left <= 0) break
            lock.wait(left)
        }
        woken = false
    }

    private fun loop() {
        var wait = RETRY_MIN
        while (true) {
            val adapter = ctx.getSystemService(BluetoothManager::class.java)?.adapter
            val addr = Prefs(ctx).device
            val why = when {
                adapter == null -> ctx.getString(R.string.why_no_bt)
                !permitted(ctx) -> ctx.getString(R.string.why_perm)
                !adapter.isEnabled -> ctx.getString(R.string.why_bt_off)
                addr == null -> ctx.getString(R.string.why_no_ipod)
                else -> {
                    val t0 = System.currentTimeMillis()
                    dialing = true
                    val r = try {
                        session(adapter.getRemoteDevice(addr))
                    } finally {
                        dialing = false
                        dialEnd = System.currentTimeMillis()
                    }
                    if (System.currentTimeMillis() - t0 > 60_000) wait = RETRY_MIN // it held a while
                    r
                }
            }
            status = ctx.getString(R.string.not_linked, why, wait / 1000)
            pause(wait)
            wait = minOf(wait * 2, RETRY_MAX)
        }
    }

    /** one connection, from dialling to its end; returns why it ended */
    @SuppressLint("MissingPermission") // permitted() was checked
    private fun session(dev: BluetoothDevice): String {
        val name = try {
            dev.name
        } catch (_: SecurityException) {
            null
        } ?: dev.address
        status = ctx.getString(R.string.connecting, name)
        val s = try {
            dev.createRfcommSocketToServiceRecord(SERVICE).also { socket = it }
        } catch (e: IOException) {
            return ctx.getString(R.string.why_bt_unavailable)
        }
        try {
            s.connect()
        } catch (e: IOException) {
            close(s)
            return ctx.getString(R.string.why_unreachable)
        }
        status = ctx.getString(R.string.linked, name)
        synchronized(queue) {
            while (queue.remove(END)) Unit
            synchronized(inflight) { // what the last link did not confirm goes first
                while (inflight.isNotEmpty()) queue.offerFirst(inflight.removeLast())
            }
        }
        val reader = Thread({ read(s) }, "nanopen-read").also {
            it.isDaemon = true
            it.start()
        }
        try {
            val out = s.outputStream
            while (true) {
                val line = queue.take()
                if (line === END) break
                synchronized(inflight) { inflight.addLast(line) }
                out.write(line.toByteArray(Charsets.UTF_8))
                out.flush()
            }
        } catch (_: IOException) {
        } catch (_: InterruptedException) {
        } finally {
            close(s)
        }
        reader.join(2000)
        return ctx.getString(R.string.why_cut)
    }

    /** the iPod's answers: "nanopen notifs 1", then "ok" or "err" per line */
    private fun read(s: BluetoothSocket) {
        try {
            val r = s.inputStream.bufferedReader(Charsets.UTF_8)
            while (true) {
                val l = r.readLine() ?: break
                if (l == "ok" || l == "err") {
                    synchronized(inflight) { inflight.removeFirstOrNull() }
                    if (l == "ok") received++
                }
            }
        } catch (_: IOException) {
        }
        queue.offerFirst(END)
    }

    private fun close(s: BluetoothSocket) {
        try {
            s.close()
        } catch (_: IOException) {
        }
        if (socket === s) socket = null
    }
}
