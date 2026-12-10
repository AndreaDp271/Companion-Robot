@file:OptIn(ExperimentalLayoutApi::class)

package app.nesson1.ui

import android.content.Intent
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.Flag
import androidx.compose.material.icons.rounded.Map
import androidx.compose.material.icons.rounded.Remove
import androidx.compose.material.icons.rounded.Share
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.nesson1.Geo
import app.nesson1.GSat
import app.nesson1.GpsInfo
import app.nesson1.MainViewModel
import app.nesson1.Proto
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.net.HttpURLConnection
import java.net.URL
import java.util.Locale
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.ln
import kotlin.math.roundToInt
import kotlin.math.tan

@Composable
internal fun GpsTab(vm: MainViewModel, withLocation: (() -> Unit) -> Unit) {
    val g by vm.gps.collectAsState()
    val ctx = LocalContext.current
    DisposableEffect(Unit) { vm.gpsWatch(true); onDispose { vm.gpsWatch(false) } }

    val info = g
    Section("Posizione del Nesso") {
        when {
            info == null -> Text("Chiedo i dati al Nesso…", color = Muted)
            !info.module -> Text(
                "Nessun dato dal modulo GPS. Collega il Quectel L80 all'header in alto (RX GPIO7, TX GPIO2, 3V3, GND).",
                color = Warn,
            )
            !info.hasFix -> {
                Text("In ricerca del fix…", color = Warn, fontWeight = FontWeight.Medium)
                Text("Satelliti visti ${info.visible}, usati ${info.used}. All'aperto il primo fix arriva in 30-60 s.", color = Muted, style = MaterialTheme.typography.bodySmall)
            }
            else -> {
                OsmMap(info.lat, info.lon, if (info.wptOk) info.wLat to info.wLon else null)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilledTonalButton(onClick = {
                        val q = String.format(Locale.US, "%.6f,%.6f", info.lat, info.lon)
                        runCatching { ctx.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse("geo:$q?q=$q(Nesso N1)"))) }
                    }) { Icon(Icons.Rounded.Map, null); Spacer(Modifier.width(6.dp)); Text("Apri in Maps") }
                    OutlinedButton(onClick = {
                        val url = String.format(Locale.US, "https://www.openstreetmap.org/?mlat=%.6f&mlon=%.6f#map=17/%.6f/%.6f", info.lat, info.lon, info.lat, info.lon)
                        ctx.startActivity(Intent.createChooser(Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, "Il mio Nesso N1 è qui: $url"), "Condividi posizione"))
                    }) { Icon(Icons.Rounded.Share, null); Spacer(Modifier.width(6.dp)); Text("Condividi") }
                }
            }
        }
        if (info != null && info.module) {
            HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
            InfoRow("Fix", when (info.fix) { 3 -> "3D"; 2 -> "2D"; else -> "nessuno" }, if (info.fix >= 3) Good else if (info.fix == 2) Warn else Muted)
            InfoRow("Satelliti usati / visti", "${info.used} / ${info.visible}")
            InfoRow("Precisione (HDOP)", if (info.hdop < 50) "%.1f".format(info.hdop) else "–",
                when { info.hdop < 2 -> Good; info.hdop < 5 -> Warn; else -> Bad })
            if (info.hasFix) {
                InfoRow("Coordinate", String.format(Locale.US, "%.6f, %.6f", info.lat, info.lon))
                InfoRow("Altitudine", "${info.alt.roundToInt()} m")
                InfoRow("Velocità", if (info.kmh >= 1.5) "${info.kmh.roundToInt()} km/h" + (if (info.course >= 0) " verso ${Geo.cardinal(info.course)}" else "") else "fermo")
            }
        }
    }

    Section("Viaggio", "Conta solo quando ti muovi (sopra 2 km/h) e il fix è buono") {
        if (info == null) { Text("–", color = Muted); return@Section }
        Row(verticalAlignment = Alignment.Bottom) {
            Text(if (info.tripKm < 10) "%.2f".format(info.tripKm) else "%.1f".format(info.tripKm), fontSize = 40.sp, fontWeight = FontWeight.Bold)
            Text(" km", color = Muted, modifier = Modifier.padding(bottom = 8.dp))
        }
        val h = info.movingSec / 3600; val m = info.movingSec / 60 % 60; val s = info.movingSec % 60
        InfoRow("In movimento", "%d:%02d:%02d".format(h, m, s))
        InfoRow("Velocità massima", "${info.tripMax.roundToInt()} km/h")
        val avg = if (info.movingSec > 10) info.tripKm / (info.movingSec / 3600.0) else 0.0
        InfoRow("Media", "${avg.roundToInt()} km/h")
        TextButton(onClick = { vm.tripReset() }) { Text("Azzera viaggio", color = Bad) }
    }

    Section("Punto di ritorno", "Sul Nesso, vista TORNA AL PUNTO: freccia e distanza per tornarci") {
        if (info?.wptOk == true) {
            InfoRow("Punto", String.format(Locale.US, "%.5f, %.5f", info.wLat, info.wLon))
            if (info.hasFix) {
                val d = Geo.distance(info.lat, info.lon, info.wLat, info.wLon)
                val b = Geo.bearing(info.lat, info.lon, info.wLat, info.wLon)
                InfoRow("Distanza", if (d < 1000) "${d.roundToInt()} m" else "%.2f km".format(d / 1000), Accent)
                InfoRow("Direzione", "${Geo.cardinal(b)} ${b.roundToInt()}°")
            }
            OutlinedButton(onClick = {
                val q = String.format(Locale.US, "%.6f,%.6f", info.wLat, info.wLon)
                runCatching { ctx.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse("geo:$q?q=$q(Punto di ritorno)"))) }
            }) { Icon(Icons.Rounded.Flag, null); Spacer(Modifier.width(6.dp)); Text("Portami al punto (Maps)") }
        } else Text("Nessun punto salvato.", color = Muted)
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            FilledTonalButton(onClick = { vm.waypointHere() }, enabled = info?.hasFix == true) { Text("Salva dov'è il Nesso") }
            FilledTonalButton(onClick = { withLocation { vm.waypointFromPhone() } }) { Text("Usa il telefono") }
            if (info?.wptOk == true) TextButton(onClick = { vm.waypointClear() }) { Text("Cancella", color = Bad) }
        }
    }

    if (info != null && info.module) GpsDiagSection(vm, info)

    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        OutlinedButton(onClick = { vm.gpsTime() }, enabled = info?.hasFix == true) { Text("Ora dal GPS") }
        OutlinedButton(onClick = { vm.goPage(Proto.PAGE_GPS) }) { Text("Mostra la pagina GPS") }
    }
}

// ---------------- diagnostica: antenna, tempo al primo fix, SNR per satellite ----------------

@Composable
private fun GpsDiagSection(vm: MainViewModel, info: GpsInfo) {
    val sats by vm.gsats.collectAsState()
    Section("Diagnostica", "Per il fix servono almeno 4 satelliti sopra 30 dB") {
        if (info.antenna == null) { Text("Aggiorna il firmware del Nesso per la diagnostica.", color = Muted); return@Section }
        InfoRow("Antenna", info.antenna, when (info.antenna) { "OK" -> Good; "?" -> Muted; else -> Bad })
        InfoRow("Primo fix", if (info.ttffSec > 0) "${info.ttffSec} s" else "in attesa (${info.sinceSec} s)",
            when { info.ttffSec in 1..60 -> Good; info.ttffSec > 60 -> Warn; else -> Muted })
        InfoRow("SNR massimo", if (info.snrMax > 0) "${info.snrMax} dB" else "–",
            when { info.snrMax >= 35 -> Good; info.snrMax >= 30 -> Warn; else -> Bad })
        InfoRow("Satelliti ≥ 30 dB / con segnale", "${info.sats30} / ${info.satsSignal}", if (info.sats30 >= 4) Good else Warn)
        InfoRow("Avvio rapido", when (info.aid) { "ACK" -> "accettato"; "NAK" -> "rifiutato"; else -> "nessuna risposta" },
            if (info.aid == "ACK") Good else Warn)
        if (sats.isNotEmpty()) {
            HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
            sats.forEach { SatBar(it) }
            Text("Linea = 30 dB. Grigio = previsto ma non ricevuto. Pieno = usato nel fix.", color = Muted, style = MaterialTheme.typography.bodySmall)
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { vm.gpsRestart(0) }) { Text("Riavvio caldo") }
            OutlinedButton(onClick = { vm.gpsRestart(2) }) { Text("Riavvio freddo") }
        }
    }
}

@Composable
private fun SatBar(s: GSat) {
    val col = when { s.snr <= 0 -> Muted; s.snr >= 35 -> Good; s.snr >= 30 -> Warn; else -> Bad }
    val line = MaterialTheme.colorScheme.outline
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text("${s.sysName.take(3)} ${s.prn}", fontSize = 12.sp, modifier = Modifier.width(64.dp))
        Canvas(Modifier.weight(1f).height(12.dp)) {
            val f = (s.snr.coerceIn(0, 50) / 50f) * size.width
            if (s.used) drawRect(col, size = size.copy(width = f))
            else drawRect(col, size = size.copy(width = f), style = Stroke(1.5.dp.toPx()))
            val x30 = size.width * 30 / 50f
            drawLine(line, Offset(x30, 0f), Offset(x30, size.height), 1.dp.toPx())
        }
        Text(if (s.snr > 0) "${s.snr}" else "–", fontSize = 12.sp, color = col, modifier = Modifier.width(32.dp).padding(start = 6.dp))
    }
}

// ---------------- mini mappa OpenStreetMap (3x3 tasselli, niente librerie) ----------------

private val tileCache = mutableStateMapOf<String, ImageBitmap>()

private suspend fun loadTile(z: Int, x: Int, y: Int): ImageBitmap? = withContext(Dispatchers.IO) {
    runCatching {
        val c = URL("https://tile.openstreetmap.org/$z/$x/$y.png").openConnection() as HttpURLConnection
        c.setRequestProperty("User-Agent", "NessoN1-app/1.0 (Android)")   // richiesto dalla tile policy di OSM
        c.connectTimeout = 8000; c.readTimeout = 10000
        try { c.inputStream.use { BitmapFactory.decodeStream(it)?.asImageBitmap() } } finally { c.disconnect() }
    }.getOrNull()
}

/** Coordinate "mondo" in tasselli (Web Mercator) per lo zoom z. */
internal fun tileXY(lat: Double, lon: Double, z: Int): Pair<Double, Double> {
    val n = (1 shl z).toDouble()
    val r = Math.toRadians(lat)
    return (lon + 180) / 360 * n to (1 - ln(tan(r) + 1 / cos(r)) / PI) / 2 * n
}

/** Segnaposto extra sulla mappa (nodi Meshtastic): pallino colorato con etichetta. */
data class MapMarker(val lat: Double, val lon: Double, val label: String, val color: Color)

/** Zoom piu' alto a cui tutti i punti stanno in ~[widthPx]x[heightPx] (tasselli a [tilePx]). */
internal fun fitZoom(points: List<Pair<Double, Double>>, widthPx: Float, heightPx: Float, tilePx: Float): Int {
    if (points.size < 2) return 15
    for (z in 17 downTo 3) {
        val xy = points.map { tileXY(it.first, it.second, z) }
        val w = (xy.maxOf { it.first } - xy.minOf { it.first }) * tilePx
        val h = (xy.maxOf { it.second } - xy.minOf { it.second }) * tilePx
        if (w < widthPx * 0.8 && h < heightPx * 0.8) return z
    }
    return 3
}

@Composable
internal fun OsmMap(
    lat: Double, lon: Double, target: Pair<Double, Double>?,
    markers: List<MapMarker> = emptyList(), startZoom: Int = 17, showCenter: Boolean = true,
) {
    var zoom by rememberSaveable(startZoom) { mutableIntStateOf(startZoom) }
    val (fx, fy) = tileXY(lat, lon, zoom)
    val tx = floor(fx).toInt(); val ty = floor(fy).toInt()
    LaunchedEffect(zoom, tx, ty) {
        for (dy in -1..1) for (dx in -1..1) {
            val key = "$zoom/${tx + dx}/${ty + dy}"
            if (key !in tileCache) loadTile(zoom, tx + dx, ty + dy)?.let { tileCache[key] = it }
        }
    }
    Box(Modifier.fillMaxWidth().height(230.dp).clip(RoundedCornerShape(14.dp))) {
        Canvas(Modifier.fillMaxSize()) {
            drawRect(Panel2)
            val ts = 256f * density / 2f   // un tassello a ~128 dp: leggibile e 3x3 coprono lo schermo
            val cx = size.width / 2; val cy = size.height / 2
            for (dy in -1..1) for (dx in -1..1) {
                val img = tileCache["$zoom/${tx + dx}/${ty + dy}"] ?: continue
                val left = cx - ((fx - tx) * ts).toFloat() + dx * ts
                val top = cy - ((fy - ty) * ts).toFloat() + dy * ts
                drawImage(img, dstOffset = IntOffset(left.roundToInt(), top.roundToInt()), dstSize = IntSize(ts.roundToInt(), ts.roundToInt()))
            }
            // punto di ritorno, se sta nella mappa
            target?.let { (wla, wlo) ->
                val (wx, wy) = tileXY(wla, wlo, zoom)
                val p = Offset(cx + ((wx - fx) * ts).toFloat(), cy + ((wy - fy) * ts).toFloat())
                if (p.x in 0f..size.width && p.y in 0f..size.height) {
                    drawCircle(Color.White, 9.dp.toPx(), p); drawCircle(Color(0xFFF97316), 7.dp.toPx(), p)
                }
            }
            // segnaposto extra (nodi) con l'etichetta accanto
            val paint = android.graphics.Paint().apply {
                isAntiAlias = true; textSize = 11.dp.toPx(); color = android.graphics.Color.BLACK
                setShadowLayer(3f, 0f, 0f, android.graphics.Color.WHITE)
            }
            markers.forEach { m ->
                val (mx, my) = tileXY(m.lat, m.lon, zoom)
                val p = Offset(cx + ((mx - fx) * ts).toFloat(), cy + ((my - fy) * ts).toFloat())
                if (p.x in -20f..size.width + 20f && p.y in -20f..size.height + 20f) {
                    drawCircle(Color.White, 7.dp.toPx(), p); drawCircle(m.color, 5.dp.toPx(), p)
                    drawContext.canvas.nativeCanvas.drawText(m.label, p.x + 9.dp.toPx(), p.y + 4.dp.toPx(), paint)
                }
            }
            if (showCenter) {
                drawCircle(Accent.copy(alpha = 0.25f), 18.dp.toPx(), Offset(cx, cy))
                drawCircle(Color.White, 8.dp.toPx(), Offset(cx, cy))
                drawCircle(Accent, 6.dp.toPx(), Offset(cx, cy))
                drawCircle(Color(0x33000000), 8.dp.toPx(), Offset(cx, cy), style = Stroke(1.dp.toPx()))
            }
        }
        Column(Modifier.align(Alignment.TopEnd).padding(8.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            FilledTonalIconButton(onClick = { if (zoom < 19) zoom++ }, modifier = Modifier.size(36.dp)) { Icon(Icons.Rounded.Add, "Zoom +") }
            FilledTonalIconButton(onClick = { if (zoom > 5) zoom-- }, modifier = Modifier.size(36.dp)) { Icon(Icons.Rounded.Remove, "Zoom -") }
        }
        Surface(color = Color(0xCCFFFFFF), shape = RoundedCornerShape(topStart = 6.dp), modifier = Modifier.align(Alignment.BottomEnd)) {
            Text("© OpenStreetMap", color = Color(0xFF333333), fontSize = 10.sp, modifier = Modifier.padding(horizontal = 4.dp, vertical = 1.dp))
        }
    }
}
