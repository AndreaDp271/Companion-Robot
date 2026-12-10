package app.nesson1

import kotlinx.serialization.Serializable
import java.util.UUID

/** UUID e formato del protocollo BLE del firmware "Nesso N1 Suite" (NessoN1_Suite.ino). */
object Proto {
    // servizio di controllo per l'app (firmware >= 1.5.0)
    val CTL_SVC: UUID = UUID.fromString("6f6a2000-b5a3-4393-a0a9-e50e24dcca9e")
    val CTL_CMD: UUID = UUID.fromString("6f6a2001-b5a3-4393-a0a9-e50e24dcca9e")
    val CTL_STA: UUID = UUID.fromString("6f6a2002-b5a3-4393-a0a9-e50e24dcca9e")
    val CTL_EVT: UUID = UUID.fromString("6f6a2003-b5a3-4393-a0a9-e50e24dcca9e")

    // servizio di config Wi-Fi (c'e' anche nei firmware vecchi)
    val WIFI_SVC: UUID = UUID.fromString("6f6a1000-b5a3-4393-a0a9-e50e24dcca9e")
    val WIFI_SSID: UUID = UUID.fromString("6f6a1001-b5a3-4393-a0a9-e50e24dcca9e")
    val WIFI_PASS: UUID = UUID.fromString("6f6a1002-b5a3-4393-a0a9-e50e24dcca9e")
    val WIFI_STAT: UUID = UUID.fromString("6f6a1003-b5a3-4393-a0a9-e50e24dcca9e")

    val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    /** Pagine della Suite, nello stesso ordine dell'enum PG_* del firmware. */
    val PAGES = listOf(
        "Companion", "Disegno", "Bolla", "Wi-Fi", "LoRa", "IR", "Torcia",
        "Crono", "Gioco", "Mouse", "GPS", "Meteo", "Setup",
    )
    const val PAGE_COMPANION = 0
    const val PAGE_GPS = 10
    const val PAGE_WEATHER = 11

    /** Timeout dello schermo (SCR_TLABEL del firmware). */
    val SCREEN_TIMEOUTS = listOf("Mai", "15 s", "30 s", "1 min", "2 min", "5 min")

    /** Emozioni della nuvoletta del companion (personality.py). */
    val EMOTIONS = listOf(
        "happy" to "Felice", "excited" to "Gasato", "love" to "Amore",
        "surprised" to "Sorpreso", "sad" to "Triste", "sleepy" to "Assonnato", "bored" to "Annoiato",
    )

    /** Animazioni meteo del companion (comando T). */
    val WEATHER_ANIMS = listOf(
        "sun" to "Sole", "moon" to "Sereno notte", "cloud" to "Nuvole", "rain" to "Pioggia",
        "storm" to "Temporale", "snow" to "Neve", "fog" to "Nebbia", "cold" to "Freddo", "hot" to "Caldo",
    )

    /** Un campo non deve contenere TAB o a capo: sono i separatori del protocollo. */
    fun clean(s: String) = s.replace('\t', ' ').replace('\n', ' ').replace('\r', ' ')
}

/** Stato che il firmware manda ogni 3 s (appStatusPush). */
@Serializable
data class NessoStatus(
    val fw: String = "?",
    val bat: Int = -1,
    val mv: Int = 0,
    val chg: Int = 0,
    val pg: Int = 0,
    val on: Int = 1,
    val ssid: String = "",
    val owm: Int = 0,
    val loc: Int = 0,
    val gps: Int = 0,
    val scr: Int = 3,
    val t: Long = 0,
    val pc: Int = 0,
    val tel: Int = 0,
    val rl: Int = 1,
    val rp: Int = 1,
    val wx: Int = 0,
)

data class WifiNet(val ssid: String, val rssi: Int, val secure: Boolean)

/** Riga "gps" del firmware (appGpsPush). */
data class GpsInfo(
    val module: Boolean, val fix: Int,
    val lat: Double, val lon: Double, val alt: Double, val kmh: Double, val course: Double,
    val used: Int, val visible: Int, val hdop: Double,
    val tripKm: Double, val tripMax: Double, val movingSec: Long,
    val wptOk: Boolean, val wLat: Double, val wLon: Double, val ageSec: Long,
    // diagnostica (firmware dal 12/2026; null se il firmware e' vecchio)
    val antenna: String? = null, val snrMax: Int = 0, val sats30: Int = 0, val satsSignal: Int = 0,
    val ttffSec: Long = 0, val sinceSec: Long = 0, val aid: String = "",
) {
    val hasFix get() = fix >= 2 && (lat != 0.0 || lon != 0.0) && ageSec in 0..10

    companion object {
        fun parse(f: List<String>): GpsInfo? = runCatching {
            GpsInfo(
                f[1] == "1", f[2].toInt(), f[3].toDouble(), f[4].toDouble(), f[5].toDouble(), f[6].toDouble(),
                f[7].toDouble(), f[8].toInt(), f[9].toInt(), f[10].toDouble(), f[11].toDouble(), f[12].toDouble(),
                f[13].toLong(), f[14] == "1", f[15].toDouble(), f[16].toDouble(), f[17].toLong(),
                f.getOrNull(18), f.getOrNull(19)?.toIntOrNull() ?: 0, f.getOrNull(20)?.toIntOrNull() ?: 0,
                f.getOrNull(21)?.toIntOrNull() ?: 0, f.getOrNull(22)?.toLongOrNull() ?: 0,
                f.getOrNull(23)?.toLongOrNull() ?: 0, f.getOrNull(24) ?: "",
            )
        }.getOrNull()
    }
}

/** Un satellite delle righe "gsat"/"gsat+" (sys,prn,elev,snr,usato[,azimut];...). snr <= 0 = previsto ma non ricevuto.
 *  azimut dal firmware 1.8.2 (-1 = sconosciuto). */
data class GSat(val sys: Int, val prn: Int, val elev: Int, val snr: Int, val used: Boolean, val az: Int = -1) {
    val sysName get() = SYS_NAMES.getOrElse(sys) { "altro" }

    companion object {
        val SYS_NAMES = listOf("GPS", "GLONASS", "Galileo", "BeiDou", "SBAS/altro")
        fun parseList(s: String?): List<GSat> = s.orEmpty().split(';').mapNotNull { e ->
            val p = e.split(',')
            if (p.size < 5) null
            else runCatching {
                GSat(p[0].toInt(), p[1].toInt(), p[2].toInt(), p[3].toInt(), p[4] == "1", p.getOrNull(5)?.toIntOrNull() ?: -1)
            }.getOrNull()
        }
    }
}

/** Riga "gmod" (firmware 1.8.2): versione del modulo GPS e DOP; pdop/vdop < 0 = non disponibile.
 *  fix = tipo di fix dalla GGA ("GPS", "DGPS/SBAS"...), vuoto con firmware senza il campo. */
data class GpsMod(val sw: String, val ic: String, val pdop: Double, val vdop: Double, val fix: String = "") {
    companion object {
        fun parse(f: List<String>): GpsMod? = runCatching {
            GpsMod(f[1].takeIf { it != "-" } ?: "", f[2].takeIf { it != "-" } ?: "", f[3].toDouble(), f[4].toDouble(), f.getOrElse(5) { "" }.takeIf { it != "?" } ?: "")
        }.getOrNull()
    }
}

// ---------------- LoRa / Meshtastic (righe lstat/lch/lnode/lmsg del firmware) ----------------

object Mesh {
    /** Preset nello stesso ordine di PRESETS[] del firmware. */
    val PRESETS = listOf("MediumFast", "LongFast", "MediumSlow", "ShortFast", "ShortSlow", "LongMod", "LongSlow")
}

data class LoraStat(
    val preset: String, val presetIdx: Int, val freq: Double, val myId: Long, val myLong: String, val myShort: String,
    val pkts: Long, val msgs: Long, val other: Long, val crc: Long, val duty: Double, val sendCh: Int, val ok: Boolean,
) {
    val myIdHex get() = "!%08x".format(myId)

    companion object {
        fun parse(f: List<String>) = runCatching {
            LoraStat(f[1], f[2].toInt(), f[3].toDouble(), f[4].toLong(), f[5], f[6], f[7].toLong(), f[8].toLong(),
                f[9].toLong(), f[10].toLong(), f[11].toDouble(), f[12].toInt(), f[13] == "1")
        }.getOrNull()
    }
}

data class LoraChan(val idx: Int, val name: String, val hash: String)

data class LoraNode(
    val id: Long, val short: String, val long: String, val rssi: Int, val snr: Int, val hops: Int,
    val heardAt: Long,   // System.currentTimeMillis() stimato
    val bat: Int, val volt: Double, val pos: Boolean, val lat: Double, val lon: Double,
) {
    val idHex get() = "!%08x".format(id)

    companion object {
        fun parse(f: List<String>) = runCatching {
            LoraNode(
                f[1].toLong(), f[2], f[3], f[4].toInt(), f[5].toInt(), f[6].toInt(),
                System.currentTimeMillis() - f[7].toLong() * 1000, f[8].toInt(), f[9].toDouble(),
                f[10] == "1", f[11].toLong() * 1e-7, f[12].toLong() * 1e-7,
            )
        }.getOrNull()
    }
}

data class LoraMsg(
    val pid: Long, val from: Long, val name: String, val at: Long, val ch: Int, val rssi: Int,
    val mine: Boolean, val relayed: Boolean, val text: String,
) {
    companion object {
        fun parse(f: List<String>) = runCatching {
            LoraMsg(f[1].toLong(), f[2].toLong(), f[3], f[4].toLong(), f[5].toInt(), f[6].toInt(),
                f[7] == "1", f[8] == "1", f.subList(9, f.size).joinToString(" "))
        }.getOrNull()
    }
}

/** Distanza in metri e direzione in gradi tra due punti (formule sferiche, come TinyGPS++). */
object Geo {
    private const val R = 6372795.0
    fun distance(la1: Double, lo1: Double, la2: Double, lo2: Double): Double {
        val p1 = Math.toRadians(la1); val p2 = Math.toRadians(la2)
        val dp = p2 - p1; val dl = Math.toRadians(lo2 - lo1)
        val a = Math.sin(dp / 2).let { it * it } + Math.cos(p1) * Math.cos(p2) * Math.sin(dl / 2).let { it * it }
        return 2 * R * Math.asin(Math.min(1.0, Math.sqrt(a)))
    }
    fun bearing(la1: Double, lo1: Double, la2: Double, lo2: Double): Double {
        val p1 = Math.toRadians(la1); val p2 = Math.toRadians(la2); val dl = Math.toRadians(lo2 - lo1)
        val y = Math.sin(dl) * Math.cos(p2)
        val x = Math.cos(p1) * Math.sin(p2) - Math.sin(p1) * Math.cos(p2) * Math.cos(dl)
        return (Math.toDegrees(Math.atan2(y, x)) + 360) % 360
    }
    fun cardinal(deg: Double) = listOf("N", "NE", "E", "SE", "S", "SO", "O", "NO")[(((deg + 22.5) % 360) / 45).toInt()]
}
