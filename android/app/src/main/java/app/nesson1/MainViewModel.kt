package app.nesson1

import android.app.Application
import android.content.Context
import android.net.Uri
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.util.Locale
import android.location.Geocoder
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull

class MainViewModel(app: Application) : AndroidViewModel(app) {
    val ble = NessoBle.get(app)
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

    // GPS del Nesso (scheda GPS)
    private val _gps = MutableStateFlow<GpsInfo?>(null)
    val gps = _gps.asStateFlow()
    private val _gsats = MutableStateFlow<List<GSat>>(emptyList())
    val gsats = _gsats.asStateFlow()
    private val _gmod = MutableStateFlow<GpsMod?>(null)
    val gmod = _gmod.asStateFlow()
    private var gpsJob: Job? = null

    // Traccia GPX registrata dal Nesso
    private val _track = MutableStateFlow<TrackInfo?>(null)
    val track = _track.asStateFlow()
    private val trackPoints = mutableListOf<TrackPoint>()
    private val _trackGot = MutableStateFlow<Int?>(null)   // punti scaricati; null = nessuno scarico in corso
    val trackGot = _trackGot.asStateFlow()
    private val _gpx = MutableStateFlow<String?>(null)     // file pronto, da salvare
    val gpx = _gpx.asStateFlow()
    private var trackJob: Job? = null

    // LoRa / Meshtastic (scheda LoRa)
    private val _loraStat = MutableStateFlow<LoraStat?>(null)
    val loraStat = _loraStat.asStateFlow()
    private val _loraChans = MutableStateFlow<List<LoraChan>>(emptyList())
    val loraChans = _loraChans.asStateFlow()
    private val _loraNodes = MutableStateFlow<Map<Long, LoraNode>>(emptyMap())
    val loraNodes = _loraNodes.asStateFlow()
    private val _loraMsgs = MutableStateFlow<List<LoraMsg>>(emptyList())
    val loraMsgs = _loraMsgs.asStateFlow()
    private var loraJob: Job? = null
    /** Posizione del telefono (per la distanza dai nodi), presa quando si apre la scheda LoRa. */
    private val _phoneLoc = MutableStateFlow<Pair<Double, Double>?>(null)
    val phoneLoc = _phoneLoc.asStateFlow()

    init {
        viewModelScope.launch { ble.events.collect(::onEvent) }
        viewModelScope.launch {
            ble.conn.collect { c ->
                if (c == NessoBle.Conn.READY) onReady()
                else { companionJob?.cancel(); gpsJob?.cancel(); loraJob?.cancel(); trackJob?.cancel(); _track.value = null; _scanning.value = false; _busy.value = null }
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
            "gps" -> GpsInfo.parse(f)?.let { _gps.value = it }
            "gsat" -> _gsats.value = GSat.parseList(f.getOrNull(1))
            "gsat+" -> _gsats.value = _gsats.value + GSat.parseList(f.getOrNull(1))   // blocchi successivi (firmware 1.8.2)
            "gmod" -> GpsMod.parse(f)?.let { _gmod.value = it }
            "trkinfo" -> _track.value = TrackInfo.parse(f)
            "trk" -> if (_trackGot.value != null && f.getOrNull(1)?.toIntOrNull() == trackPoints.size) {
                Track.parsePoints(f.getOrElse(2) { "" })?.let { trackPoints += it; _trackGot.value = trackPoints.size }
            }
            "place?" -> {   // il Nesso (GPS > COMUNE) chiede in che comune si trova
                val la = f.getOrNull(1)?.toDoubleOrNull(); val lo = f.getOrNull(2)?.toDoubleOrNull()
                if (la != null && lo != null) answerPlace(la, lo)
            }
            "lstat" -> LoraStat.parse(f)?.let { _loraStat.value = it; _loraChans.value = emptyList() }   // seguono le righe lch
            "lch" -> if (f.size >= 4) {
                val c = LoraChan(f[1].toIntOrNull() ?: 0, f[2], f[3])
                _loraChans.value = (_loraChans.value.filterNot { it.idx == c.idx } + c).sortedBy { it.idx }
            }
            "lnode" -> LoraNode.parse(f)?.let { _loraNodes.value = _loraNodes.value + (it.id to it) }
            "lmsg" -> LoraMsg.parse(f)?.let { m ->
                val key = m.pid to m.from
                _loraMsgs.value = (_loraMsgs.value.filterNot { (it.pid to it.from) == key } + m).sortedBy { it.at }.takeLast(100)
            }
            "gpstime" -> say(if (f.getOrNull(1) == "ok") "Ora presa dal GPS" else "GPS: ${f.getOrNull(2)}")
            "ntp" -> { _busy.value = null; say(if (f.getOrNull(1) == "ok") "Ora aggiornata da internet" else "NTP: ${f.getOrNull(2)}") }
            "wx" -> { _busy.value = null; say(if (f.getOrNull(1) == "ok") "Meteo aggiornato dal Nesso" else "Meteo: ${f.getOrNull(2)}") }
            "ok" -> when (f.getOrNull(1)) {
                "wifi" -> { say("Rete salvata sul Nesso: ${f.getOrNull(2)}"); _wifiTest.value = null }
                "forget" -> say("Rete dimenticata")
                "owm" -> say("Chiave OpenWeatherMap salvata")
                "find" -> say("Il Nesso ha suonato")
                "rot" -> say("Rotazione salvata")
                "wpt" -> say("Punto di ritorno salvato sul Nesso")
                "wptclear" -> say("Punto di ritorno cancellato")
                "trkclear" -> { say("Traccia cancellata dal Nesso"); gpsRefresh() }
                "trip0" -> say("Viaggio azzerato")
                "lchan" -> say("Canale salvato sul Nesso")
                "lname" -> say("Nome mandato alla mesh")
                "lscan" -> say("Ricerca del preset avviata (circa 3 minuti)")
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
        ble.send("wxset", n(w.temp), n(w.feels), n(w.hum), n(w.press), n(w.wind), w.fwCat.toString(), w.description,
            w.code.toString(), if (w.isDay) "1" else "0", n(w.windDir), w.sunrise.toString(), w.sunset.toString())
        // il firmware divide i comandi in max 20 campi: ore a gruppi di 4, giorni a gruppi di 3
        w.hours.chunked(4).forEachIndexed { k, part ->
            ble.send("wxh", (k * 4).toString(), part.size.toString(),
                *part.flatMap { listOf(it.time.toString(), n(it.temp), it.rain.toString(), it.code.toString()) }.toTypedArray())
        }
        w.days.chunked(3).forEachIndexed { k, part ->
            ble.send("wxd", (k * 3).toString(), part.size.toString(),
                *part.flatMap { listOf(it.time.toString(), it.code.toString(), n(it.max), n(it.min), it.rain.toString()) }.toTypedArray())
        }
        ble.send("comp", "W ${w.companionKind} ${Math.round(w.temp)}")
    }

    // ---------------- GPS ----------------

    /** Finche' la scheda GPS e' aperta chiede al Nesso la posizione (lui la manda ogni secondo per 15 s). */
    fun gpsWatch(on: Boolean) {
        gpsJob?.cancel()
        if (!on) return
        gpsJob = viewModelScope.launch {
            while (isActive) { ble.send("gps"); delay(10_000) }
        }
    }
    fun gpsRefresh() = ble.send("gps")
    /** Riavvio del modulo GPS: 0 caldo, 2 freddo (comando CASIC $PCAS10 nel firmware). */
    fun gpsRestart(mode: Int) { ble.send("gpsrst", mode.toString()); say(if (mode == 0) "GPS: riavvio a caldo" else "GPS: riavvio a freddo") }

    /** Geocoder di Android (usa la rete del telefono): comune, sigla/nome provincia, regione. */
    private fun answerPlace(lat: Double, lon: Double) {
        viewModelScope.launch {
            val a = withContext(Dispatchers.IO) {
                runCatching {
                    if (!Geocoder.isPresent()) null
                    else @Suppress("DEPRECATION") Geocoder(getApplication(), Locale.ITALY).getFromLocation(lat, lon, 1)?.firstOrNull()
                }.getOrNull()
            }
            val name = a?.locality ?: ""
            val prov = (a?.subAdminArea ?: "")
                .removePrefix("Provincia di ").removePrefix("Provincia del ").removePrefix("Provincia dell'")
                .removePrefix("Città Metropolitana di ").removePrefix("Città metropolitana di ")
            val reg = a?.adminArea ?: ""
            if (name.isEmpty()) ble.send("place")   // non lo so: il Nesso prova col suo WiFi
            else ble.send("place", name, prov, reg, "%.5f".format(Locale.US, lat), "%.5f".format(Locale.US, lon))
        }
    }
    fun waypointHere() = ble.send("wpthere")
    fun waypointClear() = ble.send("wptclear")
    fun tripReset() = ble.send("trip0")
    fun gpsTime() = ble.send("gpstime")

    /** Scarica la traccia a gruppi di 64 punti; se si perde una notifica richiede da dove manca. */
    fun trackDownload() {
        val n = _track.value?.points ?: return
        if (n == 0 || trackJob?.isActive == true) return
        trackJob = viewModelScope.launch {
            try {
                trackPoints.clear(); _trackGot.value = 0
                var fails = 0
                while (trackPoints.size < n) {
                    val from = trackPoints.size
                    ble.send("trkget", from.toString())
                    withTimeoutOrNull(2500) { _trackGot.first { (it ?: 0) >= minOf(n, from + 64) } }
                    if (trackPoints.size > from) fails = 0
                    else if (++fails == 4) { say("Traccia non scaricata: avvicina il telefono al Nesso e riprova"); return@launch }
                }
                val pts = trackPoints.toList()
                _gpx.value = withContext(Dispatchers.Default) { Track.gpx(pts) }
            } finally { _trackGot.value = null }
        }
    }

    fun trackClear() = ble.send("trkclear")

    /** uri null = salvataggio annullato. */
    fun saveGpx(uri: Uri?) {
        val text = _gpx.value ?: return
        _gpx.value = null
        if (uri == null) return
        viewModelScope.launch {
            val ok = withContext(Dispatchers.IO) {
                runCatching { getApplication<Application>().contentResolver.openOutputStream(uri, "wt")!!.use { it.write(text.toByteArray()) } }.isSuccess
            }
            say(if (ok) "GPX salvato" else "GPX non salvato: errore di scrittura")
        }
    }

    /** Punto di ritorno = dove si trova il telefono adesso. */
    fun waypointFromPhone() {
        viewModelScope.launch {
            val loc = Weather.location(getApplication())
            if (loc == null) { say("Posizione del telefono non disponibile"); return@launch }
            ble.send("wpt", String.format(Locale.US, "%.6f", loc.latitude), String.format(Locale.US, "%.6f", loc.longitude))
        }
    }

    // ---------------- LoRa / Meshtastic ----------------

    /** Finche' la scheda LoRa e' aperta: il Nesso tiene acceso l'ascolto e manda nodi e messaggi. */
    fun loraWatch(on: Boolean) {
        loraJob?.cancel()
        if (!on) return
        loraJob = viewModelScope.launch {
            ble.send("lora", "all")
            runCatching { Weather.location(getApplication()) }.getOrNull()?.let { _phoneLoc.value = it.latitude to it.longitude }
            while (isActive) { delay(10_000); ble.send("lora") }
        }
    }
    fun loraSend(ch: Int, text: String) {
        val t = Proto.clean(text).trim().take(200)
        if (t.isNotEmpty()) ble.send("lsend", ch.toString(), t)
    }
    fun loraPreset(idx: Int) = ble.send("lpreset", idx.toString())
    fun loraSendChannel(idx: Int) = ble.send("lsendch", idx.toString())
    fun loraAddChannel(slot: Int, name: String, psk: String) = ble.send("lchan", slot.toString(), Proto.clean(name).trim(), psk.trim())
    fun loraDelChannel(slot: Int) = ble.send("lchandel", slot.toString())
    fun loraName(long: String, short: String) = ble.send("lname", Proto.clean(long).trim(), Proto.clean(short).trim())
    fun loraScan() = ble.send("lscan")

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
        if (!GpsFeed.state.value.on) ble.disconnect()   // col GPS al telefono attivo il collegamento resta
    }
}
