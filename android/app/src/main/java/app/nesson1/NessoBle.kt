package app.nesson1

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Build
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.Json

/**
 * Collegamento BLE con il Nesso N1. Le operazioni GATT di Android vanno fatte una alla volta
 * (una nuova prima della callback della precedente fallisce in silenzio): passano tutte da una
 * coda servita da una sola coroutine, e ognuna aspetta la propria callback.
 * I permessi Bluetooth li chiede MainActivity prima di chiamare scan/connect.
 */
@SuppressLint("MissingPermission")
class NessoBle private constructor(private val ctx: Context) {

    companion object {
        @Volatile private var inst: NessoBle? = null
        /** Uno solo per processo: il GPS al telefono (servizio) lo usa anche senza la schermata aperta. */
        fun get(ctx: Context): NessoBle = inst ?: synchronized(this) { inst ?: NessoBle(ctx.applicationContext).also { inst = it } }
    }

    enum class Conn { IDLE, SCANNING, CONNECTING, READY, DISCONNECTED }

    data class Found(val device: BluetoothDevice, val name: String, val rssi: Int)

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private val json = Json { ignoreUnknownKeys = true; isLenient = true }

    private val _conn = MutableStateFlow(Conn.IDLE)
    val conn = _conn.asStateFlow()
    private val _found = MutableStateFlow<List<Found>>(emptyList())
    val found = _found.asStateFlow()
    private val _status = MutableStateFlow<NessoStatus?>(null)
    val status = _status.asStateFlow()
    private val _events = MutableSharedFlow<String>(extraBufferCapacity = 128)
    val events = _events.asSharedFlow()
    /** Il firmware ha il servizio di controllo (>= 1.5.0); altrimenti solo config Wi-Fi. */
    private val _hasControl = MutableStateFlow(false)
    val hasControl = _hasControl.asStateFlow()
    private val _deviceName = MutableStateFlow<String?>(null)
    val deviceName = _deviceName.asStateFlow()
    private val _wifiCfgStatus = MutableStateFlow<String?>(null)
    val wifiCfgStatus = _wifiCfgStatus.asStateFlow()

    private val adapter get() = ctx.getSystemService(BluetoothManager::class.java)?.adapter
    val bluetoothOn: Boolean get() = adapter?.isEnabled == true

    private var gatt: BluetoothGatt? = null
    private var cmdChr: BluetoothGattCharacteristic? = null
    private var staChr: BluetoothGattCharacteristic? = null
    private var evtChr: BluetoothGattCharacteristic? = null
    private var wSsid: BluetoothGattCharacteristic? = null
    private var wPass: BluetoothGattCharacteristic? = null
    private var wStat: BluetoothGattCharacteristic? = null

    private val queue = Channel<suspend () -> Unit>(Channel.UNLIMITED)
    @Volatile private var pending: CompletableDeferred<Boolean>? = null
    private var scanJob: Job? = null
    private var userDisconnect = false
    private var lastDevice: BluetoothDevice? = null

    private val prefs = ctx.getSharedPreferences("ble", Context.MODE_PRIVATE)
    val lastAddress: String? get() = prefs.getString("addr", null)

    init {
        scope.launch { for (op in queue) runCatching { op() } }
    }

    // ---------------- scansione ----------------

    private val scanCb = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val name = result.scanRecord?.deviceName ?: runCatching { result.device.name }.getOrNull() ?: return
            if (!name.contains("nesso", ignoreCase = true)) return
            val list = _found.value.filterNot { it.device.address == result.device.address }
            _found.value = (list + Found(result.device, name, result.rssi)).sortedByDescending { it.rssi }
        }
    }

    fun startScan() {
        val scanner = adapter?.bluetoothLeScanner ?: return
        stopScan()
        // i Nesso gia' associati (es. come mouse) compaiono anche se non stanno pubblicizzando
        _found.value = adapter?.bondedDevices.orEmpty()
            .filter { runCatching { it.name }.getOrNull()?.contains("nesso", true) == true }
            .map { Found(it, it.name ?: "Nesso N1", -100) }
        _conn.value = Conn.SCANNING
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        runCatching { scanner.startScan(null, settings, scanCb) }
        scanJob = scope.launch {
            delay(12_000)
            stopScan()
        }
    }

    fun stopScan() {
        scanJob?.cancel(); scanJob = null
        runCatching { adapter?.bluetoothLeScanner?.stopScan(scanCb) }
        if (_conn.value == Conn.SCANNING) _conn.value = Conn.IDLE
    }

    // ---------------- connessione ----------------

    fun connectLast(): Boolean {
        val addr = lastAddress ?: return false
        val dev = runCatching { adapter?.getRemoteDevice(addr) }.getOrNull() ?: return false
        connect(dev)
        return true
    }

    fun connect(device: BluetoothDevice) {
        stopScan()
        closeGatt()
        userDisconnect = false
        lastDevice = device
        prefs.edit().putString("addr", device.address).apply()
        _deviceName.value = runCatching { device.name }.getOrNull() ?: "Nesso N1"
        _conn.value = Conn.CONNECTING
        gatt = device.connectGatt(ctx, false, gattCb, BluetoothDevice.TRANSPORT_LE)
    }

    fun disconnect() {
        userDisconnect = true
        closeGatt()
        _conn.value = Conn.IDLE
    }

    private fun closeGatt() {
        pending?.complete(false); pending = null
        gatt?.let { runCatching { it.disconnect() }; runCatching { it.close() } }
        gatt = null
        cmdChr = null; staChr = null; evtChr = null; wSsid = null; wPass = null; wStat = null
        _hasControl.value = false
        _status.value = null
    }

    private val gattCb = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (g != gatt) return
            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                scope.launch { queue.send { setup(g) } }
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                val wasReady = _conn.value == Conn.READY
                closeGatt()
                _conn.value = Conn.DISCONNECTED
                // caduta inattesa (Nesso riavviato, fuori portata): un tentativo di riconnessione
                if (!userDisconnect && wasReady) lastDevice?.let { dev ->
                    scope.launch { delay(2500); if (_conn.value == Conn.DISCONNECTED) connect(dev) }
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) { pending?.complete(true) }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            pending?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            pending?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            pending?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }

        // Android 13+
        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) handleValue(c, value)
            pending?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }

        @Deprecated("Android < 13")
        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            if (Build.VERSION.SDK_INT >= 33) return
            @Suppress("DEPRECATION")
            if (status == BluetoothGatt.GATT_SUCCESS) handleValue(c, c.value ?: ByteArray(0))
            pending?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }

        // Android 13+
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            handleValue(c, value)
        }

        @Deprecated("Android < 13")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            if (Build.VERSION.SDK_INT >= 33) return
            @Suppress("DEPRECATION")
            handleValue(c, c.value ?: ByteArray(0))
        }
    }

    private fun handleValue(c: BluetoothGattCharacteristic, value: ByteArray) {
        val text = value.toString(Charsets.UTF_8)
        when (c.uuid) {
            Proto.CTL_STA -> runCatching { json.decodeFromString<NessoStatus>(text) }.onSuccess { _status.value = it }
            Proto.CTL_EVT -> if (text.isNotEmpty()) _events.tryEmit(text)
            Proto.WIFI_STAT -> _wifiCfgStatus.value = text
        }
    }

    /** Da connesso a pronto: MTU grande (stato JSON ~250 byte), servizi, notifiche. */
    private suspend fun setup(g: BluetoothGatt) {
        op { g.requestMtu(247) }
        if (!op(15_000) { g.discoverServices() }) { g.disconnect(); return }
        val ctl = g.getService(Proto.CTL_SVC)
        cmdChr = ctl?.getCharacteristic(Proto.CTL_CMD)
        staChr = ctl?.getCharacteristic(Proto.CTL_STA)
        evtChr = ctl?.getCharacteristic(Proto.CTL_EVT)
        val wifi = g.getService(Proto.WIFI_SVC)
        wSsid = wifi?.getCharacteristic(Proto.WIFI_SSID)
        wPass = wifi?.getCharacteristic(Proto.WIFI_PASS)
        wStat = wifi?.getCharacteristic(Proto.WIFI_STAT)
        if (cmdChr == null && wSsid == null) {   // non e' un Nesso con la Suite
            _events.tryEmit("err\tconnect\tservizi del Nesso non trovati")
            g.disconnect(); return
        }
        staChr?.let { enableNotify(g, it); op { g.readCharacteristic(it) } }
        evtChr?.let { enableNotify(g, it) }
        wStat?.let { enableNotify(g, it) }
        _hasControl.value = cmdChr != null
        _conn.value = Conn.READY
    }

    private suspend fun enableNotify(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
        g.setCharacteristicNotification(c, true)
        val d = c.getDescriptor(Proto.CCCD) ?: return
        val v = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
        op {
            if (Build.VERSION.SDK_INT >= 33) g.writeDescriptor(d, v) == BluetoothStatusCodes.SUCCESS
            else @Suppress("DEPRECATION") run { d.value = v; g.writeDescriptor(d) }
        }
    }

    /** Avvia un'operazione GATT e ne aspetta la callback. */
    private suspend fun op(timeoutMs: Long = 6000, start: () -> Boolean): Boolean {
        val d = CompletableDeferred<Boolean>()
        pending = d
        if (!runCatching(start).getOrDefault(false)) { pending = null; return false }
        val r = withTimeoutOrNull(timeoutMs) { d.await() } ?: false
        pending = null
        return r
    }

    private suspend fun write(c: BluetoothGattCharacteristic?, text: String): Boolean {
        val g = gatt ?: return false
        c ?: return false
        val bytes = text.toByteArray(Charsets.UTF_8)
        return op {
            if (Build.VERSION.SDK_INT >= 33)
                g.writeCharacteristic(c, bytes, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
            else @Suppress("DEPRECATION") run {
                c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                c.value = bytes
                g.writeCharacteristic(c)
            }
        }
    }

    // ---------------- comandi ----------------

    /** Manda un comando al firmware: campi separati da TAB (vedi appCmd nel firmware). */
    fun send(vararg fields: String) {
        if (_conn.value != Conn.READY || cmdChr == null) return
        val line = fields.joinToString("\t")
        scope.launch { queue.send { write(cmdChr, line) } }
    }

    /** Rete Wi-Fi: col firmware nuovo via comando, coi vecchi via il servizio di config. */
    fun sendWifi(ssid: String, pass: String) {
        if (_conn.value != Conn.READY) return
        if (cmdChr != null) { send("wifi", Proto.clean(ssid), pass.replace("\t", "")); return }
        scope.launch {
            queue.send {
                if (write(wSsid, ssid) && write(wPass, pass)) _events.tryEmit("ok\twifi\t$ssid")
                else _events.tryEmit("err\twifi\tscrittura non riuscita")
            }
        }
    }
}
