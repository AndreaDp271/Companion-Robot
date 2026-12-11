package app.nesson1

import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.location.Criteria
import android.location.Location
import android.location.LocationManager
import android.location.provider.ProviderProperties
import android.os.Build
import android.os.Bundle
import android.os.IBinder
import android.os.SystemClock
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.util.Locale
import kotlin.math.max

/**
 * GPS del Nesso come GPS del telefono. Il Nesso manda una riga "gpsf" al secondo (comando
 * "gpsfeed", rinnovato ogni 10 s: se l'app muore il Nesso smette da solo dopo 30 s) e qui la
 * posizione diventa una "posizione fittizia" di Android sui provider gps (e fused da Android 12):
 * Maps e le altre app la usano come se venisse dal GPS del telefono.
 * Serve scegliere "Nesso N1" in Opzioni sviluppatore > Seleziona app per posizione fittizia.
 * Un servizio in primo piano tiene vivo il processo mentre usi altre app.
 */
@SuppressLint("MissingPermission")
object GpsFeed {
    data class State(
        val on: Boolean = false, val fix: Boolean = false, val lat: Double = 0.0, val lon: Double = 0.0,
        val sats: Int = 0, val acc: Float = 0f, val kmh: Double = 0.0, val at: Long = 0, val count: Long = 0,
    )

    private val _state = MutableStateFlow(State())
    val state = _state.asStateFlow()
    private var scope: CoroutineScope? = null
    private var enabled = false

    private val providers: List<String>
        get() = buildList {
            add(LocationManager.GPS_PROVIDER)
            if (Build.VERSION.SDK_INT >= 31) add(LocationManager.FUSED_PROVIDER)
        }

    /** null = partito; altrimenti il motivo per cui non parte. */
    fun start(ctx: Context): String? {
        if (_state.value.on) return null
        val app = ctx.applicationContext
        val lm = app.getSystemService(LocationManager::class.java) ?: return "Posizione non disponibile"
        try {
            for (p in providers) {
                try { addProvider(lm, p) } catch (e: SecurityException) { throw e } catch (_: Exception) {
                    if (p == LocationManager.GPS_PROVIDER) return "Il telefono non accetta il provider GPS di prova"
                }
            }
        } catch (_: SecurityException) {
            return "MOCK"
        }
        enabled = false
        val ble = NessoBle.get(app)
        val sc = CoroutineScope(SupervisorJob() + Dispatchers.Default)
        scope = sc
        _state.value = State(on = true)
        sc.launch { ble.events.collect { if (it.startsWith("gpsf\t")) onLine(lm, it) } }
        sc.launch { ble.conn.collect { if (it == NessoBle.Conn.READY) ble.send("gpsfeed", "1") } }
        sc.launch {
            while (isActive) {
                delay(10_000)
                if (ble.conn.value == NessoBle.Conn.READY) ble.send("gpsfeed", "1")
                // niente dati da 10 s (Nesso lontano o senza fix): il provider si spegne, cosi'
                // le app non restano ferme su una posizione vecchia
                val s = _state.value
                if (s.fix && SystemClock.elapsedRealtime() - s.at > 10_000) { setEnabled(lm, false); _state.value = s.copy(fix = false) }
            }
        }
        ContextCompat.startForegroundService(app, Intent(app, GpsFeedService::class.java))
        return null
    }

    fun stop(ctx: Context) {
        val app = ctx.applicationContext
        scope?.cancel(); scope = null
        NessoBle.get(app).send("gpsfeed", "0")
        val lm = app.getSystemService(LocationManager::class.java)
        if (lm != null) for (p in providers) runCatching { lm.removeTestProvider(p) }   // torna il GPS vero
        enabled = false
        _state.value = State()
        app.stopService(Intent(app, GpsFeedService::class.java))
    }

    private fun addProvider(lm: LocationManager, p: String) {
        runCatching { lm.removeTestProvider(p) }
        if (Build.VERSION.SDK_INT >= 31) {
            lm.addTestProvider(
                p, ProviderProperties.Builder()
                    .setHasAltitudeSupport(true).setHasSpeedSupport(true).setHasBearingSupport(true)
                    .setAccuracy(ProviderProperties.ACCURACY_FINE).setPowerUsage(ProviderProperties.POWER_USAGE_LOW)
                    .build(),
            )
        } else {
            @Suppress("DEPRECATION")
            lm.addTestProvider(p, false, true, false, false, true, true, true, Criteria.POWER_LOW, Criteria.ACCURACY_FINE)
        }
        lm.setTestProviderEnabled(p, false)   // acceso al primo fix
    }

    private fun setEnabled(lm: LocationManager, on: Boolean) {
        if (enabled == on) return
        enabled = on
        for (p in providers) runCatching { lm.setTestProviderEnabled(p, on) }
    }

    // gpsf 1 lat lon alt kmh rotta hdop usati eta_ms  |  gpsf 0 usati  |  gpsf off
    private fun onLine(lm: LocationManager, line: String) {
        val f = line.split('\t')
        val s = _state.value
        when (f.getOrNull(1)) {
            "1" -> {
                val lat = f.getOrNull(2)?.toDoubleOrNull() ?: return
                val lon = f.getOrNull(3)?.toDoubleOrNull() ?: return
                val alt = f.getOrNull(4)?.toDoubleOrNull() ?: -9999.0
                val kmh = f.getOrNull(5)?.toDoubleOrNull() ?: -1.0
                val course = f.getOrNull(6)?.toDoubleOrNull() ?: -1.0
                val hdop = f.getOrNull(7)?.toDoubleOrNull() ?: 99.0
                val sats = f.getOrNull(8)?.toIntOrNull() ?: 0
                val age = (f.getOrNull(9)?.toLongOrNull() ?: 0L).coerceIn(0, 5000)
                val acc = max(3.0, hdop * 5.0).toFloat()   // HDOP x ~5 m di errore del segnale
                setEnabled(lm, true)
                for (p in providers) runCatching {
                    lm.setTestProviderLocation(p, Location(p).apply {
                        latitude = lat; longitude = lon
                        if (alt > -9000) { altitude = alt; verticalAccuracyMeters = acc * 1.5f }
                        if (kmh >= 0) { speed = (kmh / 3.6).toFloat(); speedAccuracyMetersPerSecond = 0.5f }
                        if (course >= 0 && kmh >= 2) { bearing = course.toFloat(); bearingAccuracyDegrees = 15f }
                        accuracy = acc
                        time = System.currentTimeMillis() - age
                        elapsedRealtimeNanos = SystemClock.elapsedRealtimeNanos() - age * 1_000_000
                        extras = Bundle().apply { putInt("satellites", sats) }
                    })
                }
                _state.value = s.copy(fix = true, lat = lat, lon = lon, sats = sats, acc = acc, kmh = max(0.0, kmh),
                    at = SystemClock.elapsedRealtime(), count = s.count + 1)
            }
            "0" -> {
                setEnabled(lm, false)
                _state.value = s.copy(fix = false, sats = f.getOrNull(2)?.toIntOrNull() ?: 0)
            }
        }
    }
}

/** Tiene vivo il processo (e quindi il collegamento BLE) mentre il telefono usa il GPS del Nesso. */
class GpsFeedService : Service() {
    private var scope: CoroutineScope? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP) { GpsFeed.stop(this); return START_NOT_STICKY }
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(CHANNEL, "GPS del Nesso", NotificationManager.IMPORTANCE_LOW))
        ServiceCompat.startForeground(this, NOTIF_ID, build(GpsFeed.state.value),
            if (Build.VERSION.SDK_INT >= 29) ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE else 0)
        if (scope == null) {
            val sc = CoroutineScope(SupervisorJob() + Dispatchers.Default)
            scope = sc
            sc.launch {
                GpsFeed.state.collect { s ->
                    if (!s.on) return@collect
                    nm.notify(NOTIF_ID, build(s))
                    delay(2000)   // non piu' di un aggiornamento ogni 2 s
                }
            }
        }
        return START_NOT_STICKY
    }

    private fun build(s: GpsFeed.State): Notification {
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        val stop = PendingIntent.getService(this, 1, Intent(this, GpsFeedService::class.java).setAction(ACTION_STOP), PendingIntent.FLAG_IMMUTABLE)
        val text = if (s.fix) String.format(Locale.ITALY, "%.5f, %.5f · ±%.0f m · %d sat", s.lat, s.lon, s.acc, s.sats)
        else "In attesa del fix del Nesso (${s.sats} sat)"
        return NotificationCompat.Builder(this, CHANNEL)
            .setSmallIcon(android.R.drawable.ic_menu_mylocation)
            .setContentTitle("Il telefono usa il GPS del Nesso")
            .setContentText(text)
            .setOngoing(true).setOnlyAlertOnce(true).setSilent(true)
            .setContentIntent(open)
            .addAction(0, "Ferma", stop)
            .build()
    }

    override fun onDestroy() { scope?.cancel(); scope = null; super.onDestroy() }

    companion object {
        private const val CHANNEL = "gpsfeed"
        private const val NOTIF_ID = 42
        private const val ACTION_STOP = "stop"
    }
}
