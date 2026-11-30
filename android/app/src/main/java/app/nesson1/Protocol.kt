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
