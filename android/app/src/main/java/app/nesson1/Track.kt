package app.nesson1

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.Instant
import java.util.Locale

/** Riga "trkinfo": traccia salvata sul Nesso (GPS > REGISTRA, firmware 1.10.0). Orari in secondi epoch. */
data class TrackInfo(val recording: Boolean, val points: Int, val start: Long, val end: Long) {
    companion object {
        fun parse(f: List<String>) = runCatching { TrackInfo(f[1] == "1", f[2].toInt(), f[3].toLong(), f[4].toLong()) }.getOrNull()
    }
}

data class TrackPoint(val time: Long, val lat: Double, val lon: Double, val alt: Int)

object Track {
    private const val BYTES = 14   // t u32, lat i32, lon i32 (1e-7 gradi), alt i16: vedi appTrkSend nel firmware

    /** Punti di una riga "trk"; null se la riga e' tronca o rovinata. */
    fun parsePoints(hex: String): List<TrackPoint>? = runCatching {
        require(hex.isNotEmpty() && hex.length % (BYTES * 2) == 0)
        val b = ByteBuffer.wrap(ByteArray(hex.length / 2) { hex.substring(it * 2, it * 2 + 2).toInt(16).toByte() }).order(ByteOrder.LITTLE_ENDIAN)
        List(b.capacity() / BYTES) { TrackPoint(b.int.toLong() and 0xFFFFFFFFL, b.int * 1e-7, b.int * 1e-7, b.short.toInt()) }
    }.getOrNull()

    fun gpx(points: List<TrackPoint>): String = buildString {
        append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n")
        append("<gpx version=\"1.1\" creator=\"Nesso N1\" xmlns=\"http://www.topografix.com/GPX/1/1\">\n<trk><name>Nesso N1</name><trkseg>\n")
        points.forEachIndexed { i, p ->
            // il Nesso salva almeno un punto ogni 30 s: un buco piu' lungo e' fix perso, non una linea retta
            if (i > 0 && p.time - points[i - 1].time > 90) append("</trkseg><trkseg>\n")
            append(String.format(Locale.US, "<trkpt lat=\"%.7f\" lon=\"%.7f\"><ele>%d</ele><time>%s</time></trkpt>\n", p.lat, p.lon, p.alt, Instant.ofEpochSecond(p.time)))
        }
        append("</trkseg></trk>\n</gpx>\n")
    }
}
