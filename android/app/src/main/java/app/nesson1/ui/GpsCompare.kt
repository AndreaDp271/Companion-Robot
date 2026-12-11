package app.nesson1.ui

import android.Manifest
import android.annotation.SuppressLint
import android.content.pm.PackageManager
import android.location.GnssStatus
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableDoubleStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat
import app.nesson1.GpsFeed
import app.nesson1.GpsInfo
import java.util.Locale
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.roundToInt
import kotlin.math.sqrt

/** Lo stesso posto visto da due GPS: il telefono (il suo GPS vero) e il Nesso. */
@SuppressLint("MissingPermission")
@Composable
internal fun GpsCompareSection(info: GpsInfo?) {
    val ctx = LocalContext.current
    val feed by GpsFeed.state.collectAsState()
    var on by remember { mutableStateOf(false) }
    var phone by remember { mutableStateOf<Location?>(null) }
    var pUsed by remember { mutableIntStateOf(0) }
    var pSeen by remember { mutableIntStateOf(0) }
    val pts = remember { mutableStateListOf<Offset>() }   // Nesso rispetto al telefono: x est, y nord (m)
    var sum by remember { mutableDoubleStateOf(0.0) }
    var worst by remember { mutableDoubleStateOf(0.0) }
    var n by remember { mutableIntStateOf(0) }
    fun reset() { pts.clear(); sum = 0.0; worst = 0.0; n = 0 }
    val perm = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { if (it) on = true }

    val active = on && !feed.on   // con "GPS al telefono" acceso il telefono riceve la posizione del Nesso
    if (active) DisposableEffect(Unit) {
        val lm = ctx.getSystemService(LocationManager::class.java)
        val l = LocationListener { phone = it }
        val cb = object : GnssStatus.Callback() {
            override fun onSatelliteStatusChanged(s: GnssStatus) {
                var u = 0
                for (i in 0 until s.satelliteCount) if (s.usedInFix(i)) u++
                pUsed = u; pSeen = s.satelliteCount
            }
        }
        runCatching {
            lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000L, 0f, l, Looper.getMainLooper())
            lm.registerGnssStatusCallback(cb, Handler(Looper.getMainLooper()))
        }
        onDispose { runCatching { lm.removeUpdates(l); lm.unregisterGnssStatusCallback(cb) }; phone = null }
    }

    val p = phone
    val pFresh = p != null && SystemClock.elapsedRealtimeNanos() - p.elapsedRealtimeNanos < 3_000_000_000L
    val both = active && pFresh && info?.hasFix == true
    // un campione per ogni posizione nuova del Nesso (circa una al secondo)
    LaunchedEffect(info) {
        if (!both || p == null || info == null) return@LaunchedEffect
        val east = (info.lon - p.longitude) * 111_320.0 * cos(Math.toRadians(p.latitude))
        val north = (info.lat - p.latitude) * 110_574.0
        val d = sqrt(east * east + north * north)
        pts.add(Offset(east.toFloat(), north.toFloat())); if (pts.size > 600) pts.removeAt(0)
        sum += d; n++; worst = max(worst, d)
    }

    Section("Confronto con il telefono", "Due GPS nello stesso posto: quanto distano e chi vede di più") {
        if (feed.on) {
            Text("Spegni «GPS al telefono»: mentre è acceso il telefono riceve la posizione del Nesso.", color = Warn)
            return@Section
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(if (on) "Confronto attivo" else "Spento", Modifier.weight(1f), fontWeight = FontWeight.Medium, color = if (on) Good else Muted)
            Switch(checked = on, onCheckedChange = { v ->
                if (!v) { on = false; reset() }
                else if (ContextCompat.checkSelfPermission(ctx, Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED) on = true
                else perm.launch(Manifest.permission.ACCESS_FINE_LOCATION)   // serve la posizione precisa per il GPS vero
            })
        }
        if (!on) return@Section

        CmpRow("", "Telefono", "Nesso", head = true)
        CmpRow("Fix", if (pFresh) "sì" else "no", if (info?.hasFix == true) (if (info.fix >= 3) "3D" else "2D") else "no")
        CmpRow("Satelliti usati / visti", "$pUsed / $pSeen", info?.let { "${it.used} / ${it.visible}" } ?: "–")
        CmpRow("Precisione", if (pFresh) "±${p!!.accuracy.roundToInt()} m" else "–",
            if (info?.hasFix == true && info.hdop < 50) "±${max(3.0, info.hdop * 5).roundToInt()} m*" else "–")
        CmpRow("Altitudine", if (pFresh && p!!.hasAltitude()) "${p.altitude.roundToInt()} m" else "–",
            if (info?.hasFix == true) "${info.alt.roundToInt()} m" else "–")
        CmpRow("Velocità", if (pFresh && p!!.hasSpeed()) "${(p.speed * 3.6).roundToInt()} km/h" else "–",
            if (info?.hasFix == true) "${info.kmh.roundToInt()} km/h" else "–")

        if (n > 0) {
            val last = pts.lastOrNull()?.let { sqrt(it.x * it.x + it.y * it.y) } ?: 0f
            Text(String.format(Locale.ITALY, "Distanza: %.1f m", last), fontSize = 22.sp, fontWeight = FontWeight.SemiBold,
                color = when { last < 5 -> Good; last < 15 -> Warn; else -> Bad })
            Text(String.format(Locale.ITALY, "media %.1f m · massima %.1f m · %d campioni", sum / n, worst, n), color = Muted)
            Scatter(pts)
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Centro = telefono, punti = Nesso (nord in alto)", color = Muted, style = MaterialTheme.typography.bodySmall, modifier = Modifier.weight(1f))
                TextButton(onClick = { reset() }) { Text("Azzera") }
            }
        } else Text(
            when {
                !pFresh -> "Aspetto il fix del telefono (all'aperto)…"
                info?.hasFix != true -> "Aspetto il fix del Nesso…"
                else -> "Raccolgo i primi campioni…"
            }, color = Warn,
        )
        Text("* stima dall'HDOP del Nesso (HDOP × 5 m); il telefono dichiara la sua precisione al 68%.",
            color = Muted, style = MaterialTheme.typography.bodySmall)
    }
}

@Composable
private fun CmpRow(label: String, a: String, b: String, head: Boolean = false) {
    Row(Modifier.fillMaxWidth()) {
        Text(label, color = Muted, modifier = Modifier.weight(1.3f))
        val w = if (head) FontWeight.SemiBold else FontWeight.Medium
        val c = if (head) Muted else MaterialTheme.colorScheme.onSurface
        Text(a, Modifier.weight(1f), textAlign = TextAlign.End, fontWeight = w, color = c)
        Text(b, Modifier.weight(1f), textAlign = TextAlign.End, fontWeight = w, color = c)
    }
}

/** Nuvola dei punti del Nesso attorno al telefono, con cerchi a 5/10/20/50/100 m. */
@Composable
private fun Scatter(pts: List<Offset>) {
    val ringCol = MaterialTheme.colorScheme.outlineVariant
    val far = pts.maxOfOrNull { sqrt(it.x * it.x + it.y * it.y) } ?: 5f
    val scaleM = listOf(5f, 10f, 20f, 50f, 100f, 200f, 500f).firstOrNull { it >= far } ?: far
    Canvas(Modifier.fillMaxWidth().height(220.dp)) {
        val c = center
        val r = size.minDimension / 2 - 6
        val k = r / scaleM
        for (m in listOf(5f, 10f, 20f, 50f, 100f, 200f, 500f)) if (m <= scaleM) drawCircle(ringCol, m * k, c, style = Stroke(1.dp.toPx()))
        drawLine(ringCol, Offset(c.x - r, c.y), Offset(c.x + r, c.y))
        drawLine(ringCol, Offset(c.x, c.y - r), Offset(c.x, c.y + r))
        pts.forEachIndexed { i, p ->
            val a = 0.25f + 0.75f * (i + 1) / pts.size   // i piu' recenti piu' pieni
            drawCircle(Color(0xFF22D3EE).copy(alpha = a), 3.dp.toPx(), Offset(c.x + p.x * k, c.y - p.y * k))
        }
        drawCircle(Color.White, 5.dp.toPx(), c)
        drawContext.canvas.nativeCanvas.drawText("${scaleM.roundToInt()} m", c.x + scaleM * k * 0.72f, c.y - scaleM * k * 0.72f,
            android.graphics.Paint().apply { color = android.graphics.Color.GRAY; textSize = 11.sp.toPx(); isAntiAlias = true })
    }
}
