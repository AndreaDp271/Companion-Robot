@file:OptIn(ExperimentalLayoutApi::class)

package app.nesson1.ui

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.provider.Settings
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.ContextCompat
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.aspectRatio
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
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Fill
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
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
import app.nesson1.GpsFeed
import app.nesson1.NessoBle
import app.nesson1.MainViewModel
import app.nesson1.Proto
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import java.net.HttpURLConnection
import java.net.URL
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.ln
import kotlin.math.roundToInt
import kotlin.math.sin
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

    TrackSection(vm)
    PhoneFeedSection()
    GpsCompareSection(info)

    if (info != null && info.module) GpsDiagSection(vm, info)

    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        OutlinedButton(onClick = { vm.gpsTime() }, enabled = info?.hasFix == true) { Text("Ora dal GPS") }
        OutlinedButton(onClick = { vm.goPage(Proto.PAGE_GPS) }) { Text("Mostra la pagina GPS") }
    }
}

// ---------------- traccia GPX (sul Nesso: GPS > REGISTRA) ----------------

@Composable
private fun TrackSection(vm: MainViewModel) {
    val t = vm.track.collectAsState().value ?: return   // firmware prima della 1.10.0
    val got by vm.trackGot.collectAsState()
    val gpx by vm.gpx.collectAsState()
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/gpx+xml")) { vm.saveGpx(it) }
    LaunchedEffect(gpx != null) {
        if (gpx != null) save.launch("nesso-" + SimpleDateFormat("yyyy-MM-dd-HHmm", Locale.US).format(Date(t.start * 1000)) + ".gpx")
    }
    Section("Traccia GPX", "Si registra sul Nesso: GPS, vista REGISTRA") {
        if (t.points == 0) Text(if (t.recording) "In registrazione, aspetto il fix." else "Nessuna traccia salvata.", color = Muted)
        else {
            val s = t.end - t.start
            InfoRow("Inizio", SimpleDateFormat("dd/MM/yyyy HH:mm", Locale.ITALY).format(Date(t.start * 1000)))
            InfoRow("Durata", "%d:%02d:%02d".format(s / 3600, s / 60 % 60, s % 60))
            InfoRow("Punti", "${t.points}")
            if (t.recording) Text("In registrazione: fermala sul Nesso per creare il GPX.", color = Warn)
            var confirm by remember { mutableStateOf(false) }
            LaunchedEffect(confirm) { if (confirm) { delay(3000); confirm = false } }
            val ready = !t.recording && got == null
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                FilledTonalButton(onClick = { vm.trackDownload() }, enabled = ready) {
                    Text(got?.let { "Scarico… ${it * 100 / t.points}%" } ?: "Crea GPX")
                }
                TextButton(onClick = { if (confirm) vm.trackClear(); confirm = !confirm }, enabled = ready) {
                    Text(if (confirm) "Tocca ancora per cancellare" else "Cancella traccia", color = if (ready) Bad else Muted)
                }
            }
        }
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
        val mod by vm.gmod.collectAsState()
        mod?.let { m ->
            if (m.fix.isNotEmpty()) InfoRow("Tipo di fix", if (m.fix == "DGPS/SBAS") "DGPS/SBAS (EGNOS)" else m.fix,
                when (m.fix) { "DGPS/SBAS", "RTK" -> Good; "GPS" -> MaterialTheme.colorScheme.onSurface; "stimato" -> Warn; else -> Muted })
            if (m.sw.isNotEmpty()) InfoRow("Firmware modulo", m.sw.substringAfterLast(',') + "  (" + m.sw.substringBefore(',') + ")")
            fun dop(d: Double) = if (d < 0) "–" else String.format(Locale.ITALY, "%.1f", d)
            InfoRow("PDOP / VDOP", "${dop(m.pdop)} / ${dop(m.vdop)}",
                when { m.pdop < 0 -> Muted; m.pdop < 3 -> Good; m.pdop < 6 -> Warn; else -> Bad })
        }
        if (sats.isNotEmpty()) {
            // satelliti in vista per costellazione, col simbolo usato anche sul Nesso
            FlowRow(horizontalArrangement = Arrangement.spacedBy(14.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                sats.groupingBy { it.sys.coerceIn(0, 4) }.eachCount().toSortedMap().forEach { (sys, n) ->
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        SatSymbol(sys, SYS_COLORS[sys])
                        Text(" ${GSat.SYS_NAMES[sys]} $n", color = SYS_COLORS[sys], fontSize = 13.sp)
                    }
                }
            }
            if (sats.any { it.az >= 0 }) { HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant); SkyMap(sats) }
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

/** Colori delle costellazioni come sul Nesso (SYS_COL): GPS, GLONASS, Galileo, BeiDou, SBAS/altro. */
private val SYS_COLORS = listOf(Color(0xFF5ABAFF), Color(0xFFFFA500), Color(0xFF80FF80), Color(0xFFFF40FF), Color(0xFFBDBDBD))

private fun snrColor(snr: Int) = when { snr <= 0 -> Muted; snr >= 35 -> Good; snr >= 30 -> Warn; else -> Bad }

/** Simbolo della costellazione, come sul Nesso: GPS cerchio, GLONASS quadrato, Galileo rombo, BeiDou triangolo, altro croce. */
private fun DrawScope.satShape(sys: Int, c: Offset, r: Float, col: Color, fill: Boolean) {
    val style = if (fill) Fill else Stroke(1.5.dp.toPx())
    when (sys) {
        0 -> drawCircle(col, r, c, style = style)
        1 -> drawRect(col, Offset(c.x - r * 0.9f, c.y - r * 0.9f), Size(r * 1.8f, r * 1.8f), style = style)
        2 -> drawPath(Path().apply {
            moveTo(c.x, c.y - r * 1.25f); lineTo(c.x + r * 1.25f, c.y); lineTo(c.x, c.y + r * 1.25f); lineTo(c.x - r * 1.25f, c.y); close()
        }, col, style = style)
        3 -> drawPath(Path().apply {
            moveTo(c.x, c.y - r * 1.2f); lineTo(c.x + r * 1.2f, c.y + r); lineTo(c.x - r * 1.2f, c.y + r); close()
        }, col, style = style)
        else -> {
            drawLine(col, Offset(c.x - r, c.y - r), Offset(c.x + r, c.y + r), 1.5.dp.toPx())
            drawLine(col, Offset(c.x - r, c.y + r), Offset(c.x + r, c.y - r), 1.5.dp.toPx())
        }
    }
}

@Composable
private fun SatSymbol(sys: Int, color: Color, fill: Boolean = true) {
    Canvas(Modifier.size(12.dp)) { satShape(sys, center, size.minDimension / 2.6f, color, fill) }
}

/** Mappa del cielo come la vista CIELO del Nesso: centro = zenit, bordo = orizzonte, nord in alto.
 *  Doppio tocco mostra/nasconde la legenda. */
@Composable
private fun SkyMap(sats: List<GSat>) {
    var legend by rememberSaveable { mutableStateOf(false) }
    val line = MaterialTheme.colorScheme.outlineVariant
    Box(
        Modifier.fillMaxWidth().aspectRatio(1f)
            .pointerInput(Unit) { detectTapGestures(onDoubleTap = { legend = !legend }) }
    ) {
        Canvas(Modifier.fillMaxSize()) {
            val r0 = size.minDimension / 2 - 14.dp.toPx()
            val c = center
            listOf(1f, 2f / 3, 1f / 3).forEach { drawCircle(line, r0 * it, c, style = Stroke(1.dp.toPx())) }   // 0, 30, 60 gradi
            drawLine(line, Offset(c.x - r0, c.y), Offset(c.x + r0, c.y), 1.dp.toPx())
            drawLine(line, Offset(c.x, c.y - r0), Offset(c.x, c.y + r0), 1.dp.toPx())
            sats.forEach { s ->
                if (s.elev < 0 || s.az < 0) return@forEach
                val r = r0 * (90 - s.elev.coerceIn(0, 90)) / 90f
                val a = Math.toRadians(s.az.toDouble())
                val p = Offset(c.x + r * sin(a).toFloat(), c.y - r * cos(a).toFloat())
                if (s.snr <= 0) drawCircle(Muted, 2.dp.toPx(), p)   // solo previsto: nessun segnale
                else satShape(s.sys, p, 6.dp.toPx(), snrColor(s.snr), s.used)
            }
        }
        Text("N", Modifier.align(Alignment.TopCenter), color = Muted, fontSize = 12.sp)
        if (legend) Surface(Modifier.align(Alignment.Center), shape = RoundedCornerShape(10.dp), tonalElevation = 6.dp, shadowElevation = 4.dp) {
            Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                GSat.SYS_NAMES.forEachIndexed { i, name ->
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        SatSymbol(i, SYS_COLORS[i]); Spacer(Modifier.width(8.dp)); Text(name, color = SYS_COLORS[i], fontSize = 13.sp)
                    }
                }
                Text("pieno = usato nel fix\nvuoto = solo ricevuto\ncolore = segnale (verde ≥ 35, giallo ≥ 30, rosso < 30 dB)\npuntino grigio = previsto, senza segnale",
                    color = Muted, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
    Text("Doppio tocco sulla mappa: legenda", color = Muted, style = MaterialTheme.typography.bodySmall)
}

@Composable
private fun SatBar(s: GSat) {
    val col = snrColor(s.snr)
    val line = MaterialTheme.colorScheme.outline
    Row(verticalAlignment = Alignment.CenterVertically) {
        SatSymbol(s.sys.coerceIn(0, 4), SYS_COLORS[s.sys.coerceIn(0, 4)])
        Spacer(Modifier.width(4.dp))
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

// ---------------- GPS al telefono (solo da qui: il Nesso non ha un comando suo) ----------------

@Composable
private fun PhoneFeedSection() {
    val ctx = LocalContext.current
    val s by GpsFeed.state.collectAsState()
    val conn by NessoBle.get(ctx).conn.collectAsState()
    var err by remember { mutableStateOf<String?>(null) }
    val notifPerm = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { err = GpsFeed.start(ctx) }
    Section("GPS al telefono", "Il telefono usa il GPS del Nesso: Maps, navigatore e tutte le altre app") {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(if (s.on) "Attivo" else "Spento", Modifier.weight(1f), fontWeight = FontWeight.Medium,
                color = if (s.on) Good else Muted)
            Switch(checked = s.on, onCheckedChange = { on ->
                err = null
                if (!on) GpsFeed.stop(ctx)
                else if (Build.VERSION.SDK_INT >= 33 &&
                    ContextCompat.checkSelfPermission(ctx, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
                ) notifPerm.launch(Manifest.permission.POST_NOTIFICATIONS)   // per la notifica fissa del servizio
                else err = GpsFeed.start(ctx)
            })
        }
        if (s.on) when {
            conn != NessoBle.Conn.READY -> Text("Nesso non collegato: riprendo appena torna.", color = Warn)
            s.fix -> Text("Posizione al telefono ±%.0f m · %d satelliti · %d aggiornamenti".format(Locale.ITALY, s.acc, s.sats, s.count), color = Good)
            else -> Text("In attesa del fix del Nesso (${s.sats} satelliti usati).", color = Warn)
        }
        when (err) {
            null -> {}
            "MOCK" -> {
                Text("Android lo permette solo all'app scelta per la posizione fittizia: Opzioni sviluppatore → " +
                    "«Seleziona app per posizione fittizia» → Nesso N1. Poi riattiva qui.", color = Warn)
                TextButton(onClick = {
                    runCatching { ctx.startActivity(Intent(Settings.ACTION_APPLICATION_DEVELOPMENT_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
                }) { Text("Apri Opzioni sviluppatore") }
            }
            else -> Text(err!!, color = Bad)
        }
        if (s.on) Text("Spegnilo quando hai finito: finché è attivo il GPS del telefono è sostituito da quello del Nesso.",
            color = Muted, style = MaterialTheme.typography.bodySmall)
    }
}
