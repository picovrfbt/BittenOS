package com.bittenos.app

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.os.Build
import android.os.ParcelUuid
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull
import java.util.UUID

/**
 * Phone alerts: this phone, off the mask's WiFi, linked to the mask over Bluetooth.
 *
 * The mask shows its calls and texts on the inside screen and sends back what the button did. The
 * link is paired once with a six-digit code shown on the inside screen, and after that it finds the
 * mask on its own whenever it is in range. Lives as long as the notification listener does, which
 * Android keeps running in the background, so no extra notification is needed to stay alive.
 */
@SuppressLint("MissingPermission")
object PhoneLink {
    val SVC: UUID = UUID.fromString("8b0e0001-7a1d-4c55-9e6b-5b1d0b17e0a1")
    private val RX: UUID = UUID.fromString("8b0e0002-7a1d-4c55-9e6b-5b1d0b17e0a1")
    private val TX: UUID = UUID.fromString("8b0e0003-7a1d-4c55-9e6b-5b1d0b17e0a1")
    private val AUDIO: UUID = UUID.fromString("8b0e0004-7a1d-4c55-9e6b-5b1d0b17e0a1")
    private val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
    const val SEP = '\u001f'
    private val DEFAULT_REPLIES = listOf("On my way!", "In suit, can't type right now", "Where are you?",
        "Meet at the entrance", "Give me 10 minutes", "Yes", "No")

    enum class St(val label: String) {
        Off("Off"), NotPaired("Not paired"), Searching("Looking for the mask"), Pairing("Pairing - type the code"),
        Connecting("Connecting"), Linked("Linked"), Away("Mask out of range"), NoBluetooth("Bluetooth is off")
    }
    val state = MutableStateFlow(St.Off)
    /** Something worth telling the user on the Phone alerts page, or null */
    val note = MutableStateFlow<String?>(null)

    // ---- settings, kept on this phone
    private lateinit var app: Context
    private val prefs by lazy { app.getSharedPreferences("phone", Context.MODE_PRIVATE) }
    val enabled = MutableStateFlow(false)
    val sendCalls = MutableStateFlow(true)
    val sendTexts = MutableStateFlow(true)
    val sendChats = MutableStateFlow(false)
    val replies = MutableStateFlow(DEFAULT_REPLIES)
    val declineText = MutableStateFlow("In suit, I'll call you back")
    val maskName = MutableStateFlow<String?>(null)
    private var maskAddr: String? = null

    /** What the mask says: the fields of one message. Set by the notification listener. */
    @Volatile var onEvent: ((List<String>) -> Unit)? = null
    /** The mask as it is now, for the quick controls: null until it has said */
    data class Mask(val anim: String, val bright: Int, val sleeping: Boolean, val display: Boolean, val rave: Boolean, val autoBright: Boolean)
    val mask = MutableStateFlow<Mask?>(null)
    /** Its faces, as file names */
    val faces = MutableStateFlow<List<String>>(emptyList())
    private val facesIn = mutableListOf<String>()
    /** Faces the button, the remote and Next pass over */
    val skip = MutableStateFlow<Set<String>>(emptySet())

    /** Dictation audio from the mask's mic */
    @Volatile var onAudio: ((ByteArray) -> Unit)? = null

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private var started = false
    private var gatt: BluetoothGatt? = null
    private var rx: BluetoothGattCharacteristic? = null
    private val outbox = Channel<ByteArray>(64)
    private var opDone: CompletableDeferred<Int>? = null
    private var scanning: ScanCallback? = null

    fun init(ctx: Context) {
        if (::app.isInitialized) return
        app = ctx.applicationContext
        enabled.value = prefs.getBoolean("enabled", false)
        sendCalls.value = prefs.getBoolean("calls", true)
        sendTexts.value = prefs.getBoolean("texts", true)
        sendChats.value = prefs.getBoolean("chats", false)
        replies.value = prefs.getString("replies", null)?.split('\n')?.filter { it.isNotBlank() } ?: DEFAULT_REPLIES
        declineText.value = prefs.getString("decline", declineText.value)!!
        maskAddr = prefs.getString("addr", null)
        maskName.value = prefs.getString("name", null)
    }

    fun setEnabled(v: Boolean) { enabled.value = v; save(); if (v) start(app) else stop() }
    fun setCalls(v: Boolean) { sendCalls.value = v; save() }
    fun setTexts(v: Boolean) { sendTexts.value = v; save() }
    fun setChats(v: Boolean) { sendChats.value = v; save() }
    fun setReplies(v: List<String>) { replies.value = v.map { it.trim() }.filter { it.isNotEmpty() }.take(8); save(); sendReplies() }
    fun setDecline(v: String) { declineText.value = v; save() }
    private fun save() = prefs.edit().putBoolean("enabled", enabled.value).putBoolean("calls", sendCalls.value)
        .putBoolean("texts", sendTexts.value).putBoolean("chats", sendChats.value)
        .putString("replies", replies.value.joinToString("\n")).putString("decline", declineText.value)
        .putString("addr", maskAddr).putString("name", maskName.value).apply()

    fun hasBtPermission(): Boolean = if (Build.VERSION.SDK_INT >= 31)
        app.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED &&
            app.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) == PackageManager.PERMISSION_GRANTED
    else app.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED

    private fun adapter(): BluetoothAdapter? = app.getSystemService(BluetoothManager::class.java)?.adapter

    // ---- the link ------------------------------------------------------------------------------

    fun start(ctx: Context) {
        init(ctx)
        if (!enabled.value) { state.value = St.Off; return }
        if (!started) {
            started = true
            val f = IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED).apply { addAction(BluetoothAdapter.ACTION_STATE_CHANGED) }
            if (Build.VERSION.SDK_INT >= 33) app.registerReceiver(btEvents, f, Context.RECEIVER_EXPORTED)
            else app.registerReceiver(btEvents, f)
            scope.launch { pump() }
        }
        connect()
    }

    fun stop() {
        stopScan()
        gatt?.let { runCatching { it.disconnect(); it.close() } }
        gatt = null; rx = null; mask.value = null
        state.value = St.Off
    }

    private fun connect() {
        if (!enabled.value || !hasBtPermission()) return
        val a = adapter()
        if (a == null || !a.isEnabled) { state.value = St.NoBluetooth; return }
        val addr = maskAddr ?: run { state.value = St.NotPaired; return }
        val dev = a.getRemoteDevice(addr)
        if (dev.bondState != BluetoothDevice.BOND_BONDED) {
            state.value = St.Pairing
            if (dev.bondState == BluetoothDevice.BOND_NONE) dev.createBond()
            return                                        // carries on when the bond lands
        }
        if (gatt != null) return
        state.value = St.Connecting
        // autoConnect: Android keeps a quiet lookout and links whenever the mask comes in range
        gatt = dev.connectGatt(app, true, cb, BluetoothDevice.TRANSPORT_LE)
    }

    /** Look for a mask with Phone alerts on, and pair with the first one found. */
    fun pairNew() {
        init(app)
        if (!hasBtPermission()) { note.value = "Allow Bluetooth first"; return }
        val a = adapter()
        if (a == null || !a.isEnabled) { state.value = St.NoBluetooth; note.value = "Turn Bluetooth on first"; return }
        stop()
        enabled.value = true; save()
        state.value = St.Searching
        note.value = null
        val scanner = a.bluetoothLeScanner ?: return
        val sc = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                if (scanning !== this) return
                stopScan()
                maskAddr = result.device.address
                maskName.value = result.scanRecord?.deviceName ?: result.device.name ?: "Mask"
                save()
                start(app)
            }
            override fun onScanFailed(errorCode: Int) { note.value = "Couldn't search for the mask (error $errorCode)"; state.value = St.NotPaired }
        }
        scanning = sc
        scanner.startScan(listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(SVC)).build()),
            ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), sc)
        scope.launch {
            delay(20000)
            if (scanning === sc) {
                stopScan()
                state.value = St.NotPaired
                note.value = "No mask found. Is Phone alerts switched on in the mask's settings, and has the mask been restarted since?"
            }
        }
    }

    private fun stopScan() {
        val sc = scanning ?: return
        scanning = null
        runCatching { adapter()?.bluetoothLeScanner?.stopScan(sc) }
    }

    /** Unpair: this phone forgets the mask (the mask keeps room for three phones anyway). */
    fun forget() {
        val addr = maskAddr
        stop()
        if (addr != null) runCatching {
            val dev = adapter()?.getRemoteDevice(addr)
            dev?.javaClass?.getMethod("removeBond")?.invoke(dev)
        }
        maskAddr = null; maskName.value = null
        save()
        state.value = St.NotPaired
    }

    private val btEvents = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            when (i.action) {
                BluetoothAdapter.ACTION_STATE_CHANGED -> {
                    val s = i.getIntExtra(BluetoothAdapter.EXTRA_STATE, -1)
                    if (s == BluetoothAdapter.STATE_ON) connect()
                    if (s == BluetoothAdapter.STATE_OFF) { gatt?.close(); gatt = null; rx = null; if (enabled.value) state.value = St.NoBluetooth }
                }
                BluetoothDevice.ACTION_BOND_STATE_CHANGED -> {
                    val dev: BluetoothDevice? = if (Build.VERSION.SDK_INT >= 33)
                        i.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
                    else @Suppress("DEPRECATION") i.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE)
                    if (dev?.address != maskAddr) return
                    val now = i.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, -1)
                    val was = i.getIntExtra(BluetoothDevice.EXTRA_PREVIOUS_BOND_STATE, -1)
                    if (now == BluetoothDevice.BOND_BONDED) { note.value = null; connect() }
                    if (now == BluetoothDevice.BOND_NONE && was == BluetoothDevice.BOND_BONDING) {
                        state.value = St.NotPaired
                        note.value = "Pairing didn't work. Check the code on the inside screen and try again."
                    }
                }
            }
        }
    }

    private val cb = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                state.value = St.Connecting
                g.requestMtu(517)
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                rx = null
                mask.value = null
                if (enabled.value && gatt === g) { state.value = St.Away; g.connect() }   // keep watching for it
            }
        }
        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) { g.discoverServices() }
        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            val svc = g.getService(SVC)
            if (svc == null) {
                note.value = "The mask answered but Phone alerts is off on it. Switch it on in the mask's settings and restart the mask."
                state.value = St.Away
                return
            }
            scope.launch {
                for (u in listOf(TX, AUDIO)) svc.getCharacteristic(u)?.let { subscribe(g, it) }
                rx = svc.getCharacteristic(RX)
                state.value = St.Linked
                note.value = null
                send("H", "1")
                sendReplies()
                send("M", "get")
            }
        }
        @Deprecated("Android 12 and below")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            @Suppress("DEPRECATION") changed(c.uuid, c.value ?: return)
        }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            changed(c.uuid, value)
        }
        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) { opDone?.complete(status) }
        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) { opDone?.complete(status) }
    }

    private fun changed(u: UUID, v: ByteArray) {
        if (u == AUDIO) { onAudio?.invoke(v); return }
        if (u != TX) return
        val f = String(v, Charsets.UTF_8).split(SEP)
        when (f[0]) {
            "state" -> if (f.size >= 7) mask.value = Mask(f[1], f[2].toIntOrNull() ?: 0, f[3] == "1", f[4] == "1", f[5] == "1", f[6] == "1")
            "faces" -> if (f.size >= 4) synchronized(facesIn) {
                if (f[1] == "1") facesIn.clear()
                facesIn += f[3].split(';').filter { it.isNotBlank() }
                if (f[2] == "1") faces.value = facesIn.sorted()
            }
            "skip" -> skip.value = f.getOrNull(1)?.split(';')?.filter { it.isNotBlank() }?.toSet() ?: emptySet()
            else -> onEvent?.invoke(f)
        }
    }

    /** One of the mask's own controls, over the link: face, next, prev, bright, sleep, display, rave, get */
    fun control(vararg f: String) = send("M", *f)

    private suspend fun subscribe(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
        g.setCharacteristicNotification(c, true)
        val d = c.getDescriptor(CCCD) ?: return
        val on = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
        op {
            if (Build.VERSION.SDK_INT >= 33) g.writeDescriptor(d, on) == BluetoothStatusCodes.SUCCESS
            else { @Suppress("DEPRECATION") run { d.value = on; g.writeDescriptor(d) } }
        }
    }

    /** One GATT operation at a time, as Android insists: start it, then wait for its callback. */
    private suspend fun op(start: () -> Boolean): Boolean {
        val done = CompletableDeferred<Int>()
        opDone = done
        if (!start()) return false
        return withTimeoutOrNull(3000) { done.await() } == BluetoothGatt.GATT_SUCCESS
    }

    private suspend fun pump() {
        for (data in outbox) {
            val g = gatt ?: continue
            val c = rx ?: continue
            op {
                if (Build.VERSION.SDK_INT >= 33)
                    g.writeCharacteristic(c, data, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
                else @Suppress("DEPRECATION") run {
                    c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT; c.value = data; g.writeCharacteristic(c)
                }
            }
        }
    }

    val linked get() = state.value == St.Linked

    /** Sends one message: its fields, split by the unit separator. Dropped if the mask isn't there. */
    fun send(vararg fields: String) {
        if (!linked) return
        var b = fields.joinToString(SEP.toString()).toByteArray(Charsets.UTF_8)
        if (b.size > 500) b = b.copyOf(500)
        outbox.trySend(b)
    }

    private fun sendReplies() = send("R", *replies.value.map { MaskText.clean(it, 60) }.toTypedArray())

    /** Faster exchanges while dictating, gentler on the battery the rest of the time */
    fun fast(on: Boolean) {
        gatt?.requestConnectionPriority(if (on) BluetoothGatt.CONNECTION_PRIORITY_HIGH else BluetoothGatt.CONNECTION_PRIORITY_BALANCED)
    }

}

/** The inside screen's font is plain ASCII: accents lose their marks, curly quotes go straight, emoji go. */
object MaskText {
    fun clean(s: CharSequence?, max: Int): String {
        if (s == null) return ""
        var t = java.text.Normalizer.normalize(s.toString(), java.text.Normalizer.Form.NFD)
            .replace(Regex("\\p{M}+"), "")
            .replace('‘', '\'').replace('’', '\'').replace('“', '"').replace('”', '"')
            .replace('–', '-').replace('—', '-').replace("…", "...")
            .replace(Regex("[\\r\\n\\t]+"), " ")
            .replace(Regex("[^\\x20-\\x7E]"), "")
            .replace(Regex(" {2,}"), " ").trim()
        if (t.length > max) t = t.take(max - 3).trimEnd() + "..."
        return t
    }
}
