package app.nesson1

import android.annotation.SuppressLint
import android.content.Context
import android.location.Location
import android.location.LocationManager
import android.os.Build
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.double
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import java.net.HttpURLConnection
import java.net.URL
import java.time.LocalDate
import java.time.MonthDay
import java.util.Locale
import kotlin.coroutines.resume

/** Meteo calcolato sul telefono con Open-Meteo (gratis, senza chiave) e mandato al Nesso. */
data class PhoneWeather(
    val lat: Double, val lon: Double,
    val temp: Double, val feels: Double, val hum: Double, val press: Double, val wind: Double,
    val code: Int, val isDay: Boolean,
    /** prossime ore, ogni 3 ore: epoch, temperatura, codice WMO */
    val forecast: List<Triple<Long, Double, Int>>,
) {
    /** Categoria del firmware: WX_CLEAR, WX_CLOUDS, WX_RAIN, WX_STORM, WX_SNOW, WX_FOG, WX_OTHER */
    val fwCat get() = Weather.fwCat(code)
    val description get() = Weather.describe(code)
    /** Animazione del companion, stessa logica di weather_kind() in companion.py */
    val companionKind get() = Weather.companionKind(code, temp, isDay)
}

object Weather {
    private val json = Json { ignoreUnknownKeys = true }

    suspend fun fetch(lat: Double, lon: Double): PhoneWeather = withContext(Dispatchers.IO) {
        val url = String.format(
            Locale.US,
            "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f" +
                "&current=temperature_2m,apparent_temperature,relative_humidity_2m,pressure_msl,wind_speed_10m,weather_code,is_day" +
                "&hourly=temperature_2m,weather_code&forecast_hours=16&timeformat=unixtime&timezone=auto",
            lat, lon,
        )
        val conn = URL(url).openConnection() as HttpURLConnection
        conn.connectTimeout = 10_000; conn.readTimeout = 15_000
        conn.setRequestProperty("User-Agent", "NessoN1-app")
        val body = try {
            if (conn.responseCode != 200) error("Open-Meteo: HTTP ${conn.responseCode}")
            conn.inputStream.bufferedReader().readText()
        } finally { conn.disconnect() }
        val root = json.parseToJsonElement(body).jsonObject
        val cur = root["current"]!!.jsonObject
        val hourly = root["hourly"]!!.jsonObject
        val times = hourly["time"]!!.jsonArray.map { it.jsonPrimitive.long }
        val temps = hourly["temperature_2m"]!!.jsonArray.map { it.jsonPrimitive.double }
        val codes = hourly["weather_code"]!!.jsonArray.map { it.jsonPrimitive.int }
        val now = System.currentTimeMillis() / 1000
        val fc = times.indices.filter { times[it] > now }.filterIndexed { i, _ -> i % 3 == 0 }.take(5)
            .map { Triple(times[it], temps[it], codes[it]) }
        PhoneWeather(
            lat, lon,
            temp = cur.d("temperature_2m"), feels = cur.d("apparent_temperature"),
            hum = cur.d("relative_humidity_2m"), press = cur.d("pressure_msl"), wind = cur.d("wind_speed_10m"),
            code = cur["weather_code"]!!.jsonPrimitive.int, isDay = cur["is_day"]!!.jsonPrimitive.int == 1,
            forecast = fc,
        )
    }

    private fun JsonObject.d(k: String) = this[k]?.jsonPrimitive?.double ?: 0.0

    fun fwCat(code: Int) = when (code) {
        0, 1 -> 0
        2, 3 -> 1
        in 51..67, in 80..82 -> 2
        in 95..99 -> 3
        in 71..77, 85, 86 -> 4
        45, 48 -> 5
        else -> 6
    }

    fun companionKind(code: Int, temp: Double, isDay: Boolean) = when {
        code >= 95 -> "storm"
        code in 71..77 || code == 85 || code == 86 -> "snow"
        code in 51..67 || code in 80..82 -> "rain"
        temp <= 5 -> "cold"
        temp >= 29 -> "hot"
        code == 45 || code == 48 -> "fog"
        code == 0 || code == 1 -> if (isDay) "sun" else "moon"
        else -> "cloud"
    }

    fun describe(code: Int) = when (code) {
        0 -> "sereno"
        1 -> "poco nuvoloso"
        2 -> "parz. nuvoloso"
        3 -> "coperto"
        45, 48 -> "nebbia"
        51, 53, 55 -> "pioviggine"
        56, 57 -> "pioviggine gelata"
        61 -> "pioggia debole"
        63 -> "pioggia"
        65 -> "pioggia forte"
        66, 67 -> "pioggia gelata"
        71, 73, 75, 77 -> "neve"
        80, 81, 82 -> "rovesci"
        85, 86 -> "rovesci di neve"
        95 -> "temporale"
        96, 99 -> "temporale con grandine"
        else -> "variabile"
    }

    // ---------------- posizione del telefono ----------------

    /** Ultima posizione nota o, se troppo vecchia, una nuova lettura (rete o GPS). */
    @SuppressLint("MissingPermission")
    suspend fun location(ctx: Context): Location? {
        val lm = ctx.getSystemService(LocationManager::class.java) ?: return null
        val providers = lm.getProviders(true)
        val last = providers.mapNotNull { runCatching { lm.getLastKnownLocation(it) }.getOrNull() }
            .maxByOrNull { it.time }
        if (last != null && System.currentTimeMillis() - last.time < 30 * 60_000) return last
        val provider = when {
            LocationManager.NETWORK_PROVIDER in providers -> LocationManager.NETWORK_PROVIDER
            LocationManager.GPS_PROVIDER in providers -> LocationManager.GPS_PROVIDER
            else -> return last
        }
        val fresh = withTimeoutOrNull(20_000) {
            suspendCancellableCoroutine<Location?> { cont ->
                if (Build.VERSION.SDK_INT >= 30) {
                    lm.getCurrentLocation(provider, null, ctx.mainExecutor) { cont.resume(it) }
                } else {
                    @Suppress("DEPRECATION")
                    lm.requestSingleUpdate(provider, { cont.resume(it) }, ctx.mainLooper)
                }
            }
        }
        return fresh ?: last
    }
}

/** Festa di oggi, stessa logica di feasts.py del Desktop Companion. */
object Feasts {
    private fun easter(y: Int): LocalDate {
        val a = y % 19; val b = y / 100; val c = y % 100
        val d = b / 4; val e = b % 4
        val f = (b + 8) / 25; val g = (b - f + 1) / 3
        val h = (19 * a + b - d - g + 15) % 30
        val i = c / 4; val k = c % 4
        val l = (32 + 2 * e + 2 * i - h - k) % 7
        val m = (a + 11 * h + 22 * l) / 451
        val month = (h + l - 7 * m + 114) / 31
        val day = (h + l - 7 * m + 114) % 31 + 1
        return LocalDate.of(y, month, day)
    }

    fun today(t: LocalDate = LocalDate.now()): String? {
        val md = MonthDay.from(t)
        fun on(m: Int, d: Int) = md == MonthDay.of(m, d)
        if (on(12, 31) || on(1, 1)) return "capodanno"
        if (on(1, 6)) return "befana"
        if (on(2, 14)) return "sanvalentino"
        val e = easter(t.year)
        if (!t.isBefore(e.minusDays(52)) && !t.isAfter(e.minusDays(47))) return "carnevale"
        if (t == e || t == e.plusDays(1)) return "pasqua"
        if (on(4, 25) || on(6, 2)) return "italia"
        if (on(8, 15)) return "ferragosto"
        if (on(10, 31)) return "halloween"
        if (md in MonthDay.of(12, 8)..MonthDay.of(12, 30) || md in MonthDay.of(1, 2)..MonthDay.of(1, 5)) return "natale"
        return null
    }
}
