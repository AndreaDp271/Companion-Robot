package app.nesson1

import android.app.Application
import android.content.Context
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.util.Locale

class MainViewModel(app: Application) : AndroidViewModel(app) {
    val ble = NessoBle(app)
    private val prefs = app.getSharedPreferences("app", Context.MODE_PRIVATE)

    /** Messaggi brevi per la snackbar. */
    private val _toast = MutableSharedFlow<String>(extraBufferCapacity = 16)
    val toast = _toast.asSharedFlow()

    // Wi-Fi
    private val _nets = MutableStateFlow<List<WifiNet>>(emptyList())
    val nets = _nets.asStateFlow()
    private val _scanning = MutableStateFlow(false)
    val scanning = _scanning.asStateFlow()
    private val _wifiTest = MutableStateFlow<String?>(null)
    val wifiTest = _wifiTest.asStateFlow()
    private val _busy = MutableStateFlow<String?>(null)   // operazione lunga sul Nesso (test, NTP, meteo)
    val busy = _busy.asStateFlow()

    // Meteo
    private val _weather = MutableStateFlow<PhoneWeather?>(null)
    val weather = _weather.asStateFlow()
    private val _weatherBusy = MutableStateFlow(false)
    val weatherBusy = _weatherBusy.asStateFlow()

    // Companion dal telefono
    private val _companion = MutableStateFlow(prefs.getBoolean("companion", false))
    val companion = _companion.asStateFlow()
    private var companionJob: Job? = null

    init {
        viewModelScope.launch { ble.events.collect(::onEvent) }
        viewModelScope.launch {
            ble.conn.collect { c ->
                if (c == NessoBle.Conn.READY) onReady()
                else { companionJob?.cancel(); _scanning.value = false; _busy.value = null }
            }
        }
    }

    private fun say(s: String) { _toast.tryEmit(s) }

    private fun onReady() {
        if (!ble.hasControl.value) {
            say("Firmware vecchio: funziona solo il Wi-Fi. Aggiorna il Nesso alla 1.5.0")
            return
        }
        // il Nesso non ha batteria tampone per l'orologio: all'avvio parte dal 2024
        syncTime(quiet = true)
        if (_companion.value) startCompanionLoop()
    }

    private fun onEvent(line: String) {
        val f = line.split('\t')
        when (f[0]) {
            "scan" -> { _nets.value = emptyList(); _scanning.value = true }
            "net" -> if (f.size >= 4) {
                val n = WifiNet(f.subList(3, f.size).joinToString("\t"), f[1].toIntOrNull() ?: -100, f[2] == "1")
                // stesso nome su piu' access point: tengo il segnale migliore
                val others = _nets.value.filterNot { it.ssid == n.ssid }
                val best = _nets.value.firstOrNull { it.ssid == n.ssid }?.takeIf { it.rssi >= n.rssi } ?: n
                _nets.value = (others + best).sortedByDescending { it.rssi }
            }
            "scanend" -> _scanning.value = false
            "test" -> {
                _busy.value = null
                _wifiTest.value = if (f.getOrNull(1) == "ok")
                    "Connesso! IP ${f.getOrNull(2)} · segnale ${f.getOrNull(3)} dBm"
                else "Non si connette: ${f.getOrNull(2) ?: "errore"}"
            }
            "ntp" -> { _busy.value = null; say(if (f.getOrNull(1) == "ok") "Ora aggiornata da internet" else "NTP: ${f.getOrNull(2)}") }
            "wx" -> { _busy.value = null; say(if (f.getOrNull(1) == "ok") "Meteo aggiornato dal Nesso" else "Meteo: ${f.getOrNull(2)}") }
            "ok" -> when (f.getOrNull(1)) {
                "wifi" -> { say("Rete salvata sul Nesso: ${f.getOrNull(2)}"); _wifiTest.value = null }
                "forget" -> say("Rete dimenticata")
                "owm" -> say("Chiave OpenWeatherMap salvata")
                "find" -> say("Il Nesso ha suonato")
                "rot" -> say("Rotazione salvata")
            }
            "err" -> { _busy.value = null; say(f.getOrNull(2) ?: "Errore (${f.getOrNull(1)})") }
        }
    }

    // ---------------- dispositivo ----------------

    fun syncTime(quiet: Boolean = false) {
        ble.send("time", (System.currentTimeMillis() / 1000).toString())
        if (!quiet) say("Ora del telefono mandata al Nesso")
    }
    fun find() = ble.send("find")
    fun wake() = ble.send("wake")
    fun goPage(p: Int) = ble.send("page", p.toString())
    fun setScreenTimeout(i: Int) = ble.send("scr", i.toString())
    fun tv(on: Boolean) { ble.send("ir", if (on) "on" else "off"); say(if (on) "Codici TV: accensione" else "Codici TV: spegnimento") }
    fun setRotation(axis: Char, inverted: Boolean) = ble.send("rot", axis.toString(), if (inverted) "-1" else "1")

    // ---------------- Wi-Fi ----------------

    fun scanWifi() {
        _nets.value = emptyList(); _scanning.value = true
        ble.send("scan")
        viewModelScope.launch { delay(15_000); _scanning.value = false }
    }
    fun saveWifi(ssid: String, pass: String) = ble.sendWifi(ssid, pass)
    fun testWifi() { _wifiTest.value = null; _busy.value = "Provo la connessione..."; ble.send("test") }
    fun ntp() { _busy.value = "Sincronizzo l'ora via internet..."; ble.send("ntp") }
    fun forgetWifi() = ble.send("forget")

    // ---------------- meteo ----------------

    val owmKey: String get() = prefs.getString("owm", "") ?: ""

    fun saveOwm(key: String) {
        prefs.edit().putString("owm", key.trim()).apply()
        ble.send("owm", Proto.clean(key.trim()))
    }

    fun nessoWeatherRefresh() { _busy.value = "Il Nesso scarica il meteo..."; ble.send("wx") }

    /** Posizione del telefono + Open-Meteo -> posizione, meteo attuale e prossime ore sul Nesso. */
    fun pushPhoneWeather(showPage: Boolean = true) {
        if (_weatherBusy.value) return
        _weatherBusy.value = true
        viewModelScope.launch {
            try {
                val loc = Weather.location(getApplication())
                if (loc == null) { say("Posizione non disponibile: attiva la localizzazione"); return@launch }
                val w = Weather.fetch(loc.latitude, loc.longitude)
                _weather.value = w
                sendWeather(w)
                if (showPage) goPage(Proto.PAGE_WEATHER)
                say("Meteo mandato al Nesso")
            } catch (e: Exception) {
                say("Meteo non disponibile: ${e.message ?: "errore di rete"}")
            } finally { _weatherBusy.value = false }
        }
    }

    private fun sendWeather(w: PhoneWeather) {
        fun n(v: Double) = String.format(Locale.US, "%.1f", v)
        ble.send("loc", String.format(Locale.US, "%.5f", w.lat), String.format(Locale.US, "%.5f", w.lon))
        ble.send("wxset", n(w.temp), n(w.feels), n(w.hum), n(w.press), n(w.wind), w.fwCat.toString(), w.description)
        val fc = w.forecast.flatMap { (t, temp, code) -> listOf(t.toString(), n(temp), Weather.fwCat(code).toString()) }
        ble.send("wxfc", w.forecast.size.toString(), *fc.toTypedArray())
        ble.send("comp", "W ${w.companionKind} ${Math.round(w.temp)}")
    }

    // ---------------- companion ----------------

    fun setCompanion(on: Boolean) {
        _companion.value = on
        prefs.edit().putBoolean("companion", on).apply()
        if (on) { startCompanionLoop(); goPage(Proto.PAGE_COMPANION) } else companionJob?.cancel()
    }

    /** Battito ogni 3 s (la faccia resta viva senza PC), festa del giorno e meteo ogni 15 min. */
    private fun startCompanionLoop() {
        companionJob?.cancel()
        if (ble.conn.value != NessoBle.Conn.READY || !ble.hasControl.value) return
        companionJob = viewModelScope.launch {
            ble.send("phone")
            ble.send("comp", "F ${Feasts.today() ?: "-"}")
            var lastWx = 0L
            while (isActive) {
                ble.send("phone")
                if (System.currentTimeMillis() - lastWx > 15 * 60_000) {
                    lastWx = System.currentTimeMillis()
                    _weather.value?.let { sendCompanionWeather(it) } ?: pushPhoneWeather(showPage = false)
                }
                delay(3000)
            }
        }
    }

    private fun sendCompanionWeather(w: PhoneWeather) = ble.send("comp", "W ${w.companionKind} ${Math.round(w.temp)}")

    fun companionSay(emotion: String, text: String) {
        val t = Proto.clean(text).trim().take(60)
        if (t.isEmpty()) return
        ble.send("phone")
        ble.send("comp", "M $emotion $t")
    }

    fun companionMood(mood: String) { ble.send("phone"); ble.send("comp", "E $mood") }
    fun companionWeatherAnim(kind: String) { ble.send("phone"); ble.send("comp", "T $kind") }

    override fun onCleared() {
        ble.disconnect()
    }
}
