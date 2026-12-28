@file:OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)

package app.nesson1.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.Send
import androidx.compose.material.icons.rounded.BatteryChargingFull
import androidx.compose.material.icons.rounded.BluetoothSearching
import androidx.compose.material.icons.rounded.Cloud
import androidx.compose.material.icons.rounded.Face
import androidx.compose.material.icons.rounded.CellTower
import androidx.compose.material.icons.rounded.GpsFixed
import androidx.compose.material.icons.rounded.LinkOff
import androidx.compose.material.icons.rounded.Lock
import androidx.compose.material.icons.rounded.Memory
import androidx.compose.material.icons.rounded.NotificationsActive
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Schedule
import androidx.compose.material.icons.rounded.Tv
import androidx.compose.material.icons.rounded.Visibility
import androidx.compose.material.icons.rounded.VisibilityOff
import androidx.compose.material.icons.rounded.Wifi
import androidx.compose.material.icons.rounded.WbSunny
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import app.nesson1.MainViewModel
import app.nesson1.NessoBle
import app.nesson1.NessoStatus
import app.nesson1.Proto
import app.nesson1.Weather
import app.nesson1.WifiNet
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import kotlin.math.abs
import kotlin.math.roundToInt

private enum class Tab(val label: String, val icon: ImageVector) {
    DEVICE("Nesso", Icons.Rounded.Memory),
    WIFI("Wi-Fi", Icons.Rounded.Wifi),
    GPS("GPS", Icons.Rounded.GpsFixed),
    LORA("LoRa", Icons.Rounded.CellTower),
    WEATHER("Meteo", Icons.Rounded.WbSunny),
    COMPANION("Companion", Icons.Rounded.Face),
}

@Composable
fun App(vm: MainViewModel, withBle: (() -> Unit) -> Unit, withLocation: (() -> Unit) -> Unit) {
    val conn by vm.ble.conn.collectAsState()
    val snack = remember { SnackbarHostState() }
    LaunchedEffect(Unit) { vm.toast.collect { snack.showSnackbar(it) } }

    if (conn != NessoBle.Conn.READY) {
        Scaffold(snackbarHost = { SnackbarHost(snack) }) { pad ->
            ConnectScreen(vm, conn, withBle, Modifier.padding(pad))
        }
        return
    }

    val status by vm.ble.status.collectAsState()
    val name by vm.ble.deviceName.collectAsState()
    val hasControl by vm.ble.hasControl.collectAsState()
    var tab by rememberSaveable { mutableStateOf(Tab.DEVICE) }

    Scaffold(
        snackbarHost = { SnackbarHost(snack) },
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(name ?: "Nesso N1", fontWeight = FontWeight.SemiBold)
                        Text(
                            if (hasControl) "connesso · firmware ${status?.fw ?: "…"}" else "connesso · firmware vecchio (solo Wi-Fi)",
                            style = MaterialTheme.typography.labelMedium, color = Muted,
                        )
                    }
                },
                actions = {
                    status?.let { BatteryBadge(it) }
                    IconButton(onClick = { vm.ble.disconnect() }) { Icon(Icons.Rounded.LinkOff, "Disconnetti") }
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = Bg),
            )
        },
        bottomBar = {
            NavigationBar(containerColor = Panel) {
                Tab.entries.forEach { t ->
                    NavigationBarItem(
                        selected = tab == t, onClick = { tab = t },
                        icon = { Icon(t.icon, null) }, label = { Text(t.label, maxLines = 1, softWrap = false, style = MaterialTheme.typography.labelSmall) },
                        enabled = hasControl || t == Tab.WIFI,
                    )
                }
            }
        },
    ) { pad ->
        val shown = if (hasControl) tab else Tab.WIFI
        Column(
            Modifier.padding(pad).fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 16.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            when (shown) {
                Tab.DEVICE -> DeviceTab(vm, status)
                Tab.WIFI -> WifiTab(vm, status, hasControl)
                Tab.GPS -> GpsTab(vm, withLocation)
                Tab.LORA -> LoraTab(vm)
                Tab.WEATHER -> WeatherTab(vm, status, withLocation)
                Tab.COMPANION -> CompanionTab(vm, status, withLocation)
            }
            Spacer(Modifier.height(8.dp))
        }
    }
}

// ============================ connessione ============================

@Composable
private fun ConnectScreen(vm: MainViewModel, conn: NessoBle.Conn, withBle: (() -> Unit) -> Unit, modifier: Modifier) {
    val found by vm.ble.found.collectAsState()
    Column(
        modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(24.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        Spacer(Modifier.height(24.dp))
        NessoFace(Modifier.size(width = 200.dp, height = 120.dp), happy = conn == NessoBle.Conn.CONNECTING)
        Text("Nesso N1", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold)
        Text(
            when (conn) {
                NessoBle.Conn.SCANNING -> "Cerco il Nesso qui intorno…"
                NessoBle.Conn.CONNECTING -> "Mi collego…"
                NessoBle.Conn.DISCONNECTED -> "Collegamento perso. Il Nesso è acceso e vicino?"
                else -> "Accendi il Nesso N1: il Bluetooth parte da solo all'avvio."
            },
            color = Muted, style = MaterialTheme.typography.bodyLarge,
        )
        if (!vm.ble.bluetoothOn) Text("Il Bluetooth del telefono è spento.", color = Warn)

        if (conn == NessoBle.Conn.SCANNING || conn == NessoBle.Conn.CONNECTING) LinearProgressIndicator(Modifier.fillMaxWidth())

        Button(
            onClick = { withBle { vm.ble.startScan() } },
            enabled = conn != NessoBle.Conn.SCANNING && conn != NessoBle.Conn.CONNECTING,
            modifier = Modifier.fillMaxWidth().height(52.dp),
        ) {
            Icon(Icons.Rounded.BluetoothSearching, null); Spacer(Modifier.width(8.dp)); Text("Cerca il Nesso")
        }
        if (vm.ble.lastAddress != null) {
            OutlinedButton(
                onClick = { withBle { vm.ble.connectLast() } },
                enabled = conn != NessoBle.Conn.CONNECTING,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Ricollegati all'ultimo Nesso") }
        }

        found.forEach { f ->
            Surface(
                color = Panel, shape = RoundedCornerShape(14.dp),
                modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).clickable { withBle { vm.ble.connect(f.device) } },
            ) {
                Row(Modifier.padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(f.name, fontWeight = FontWeight.SemiBold)
                        Text(if (f.rssi <= -100) "già associato" else "segnale ${f.rssi} dBm", color = Muted, style = MaterialTheme.typography.bodySmall)
                    }
                    Text("Collega", color = Accent, fontWeight = FontWeight.SemiBold)
                }
            }
        }
    }
}

/** La faccia del companion, come sul Nesso: due occhioni con sopracciglia e bocca. */
@Composable
fun NessoFace(modifier: Modifier, happy: Boolean = false) {
    Canvas(modifier) {
        val w = size.width; val h = size.height
        drawRoundRect(Panel, cornerRadius = CornerRadius(28f, 28f))
        val eyeW = w * 0.15f; val eyeH = h * 0.36f
        listOf(0.33f, 0.67f).forEach { cx ->
            drawRoundRect(Accent, Offset(w * cx - eyeW / 2, h * 0.30f), Size(eyeW, eyeH), CornerRadius(eyeW / 2, eyeW / 2))
            drawCircle(Color.White, eyeW * 0.18f, Offset(w * cx + eyeW * 0.15f, h * 0.38f))
        }
        val bs = Stroke(width = h * 0.045f, cap = StrokeCap.Round)
        drawLine(Accent, Offset(w * 0.25f, h * 0.20f), Offset(w * 0.40f, h * if (happy) 0.16f else 0.19f), bs.width, StrokeCap.Round)
        drawLine(Accent, Offset(w * 0.60f, h * if (happy) 0.16f else 0.19f), Offset(w * 0.75f, h * 0.20f), bs.width, StrokeCap.Round)
        drawArc(
            Color.White, startAngle = 20f, sweepAngle = 140f, useCenter = false,
            topLeft = Offset(w * 0.43f, h * (if (happy) 0.62f else 0.68f)), size = Size(w * 0.14f, h * (if (happy) 0.16f else 0.08f)), style = bs,
        )
    }
}

// ============================ pezzi comuni ============================

@Composable
internal fun Section(title: String, subtitle: String? = null, content: @Composable ColumnScope.() -> Unit) {
    Surface(color = Panel, shape = RoundedCornerShape(18.dp), modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
            if (subtitle != null) Text(subtitle, color = Muted, style = MaterialTheme.typography.bodySmall)
            content()
        }
    }
}

@Composable
internal fun InfoRow(label: String, value: String, valueColor: Color = MaterialTheme.colorScheme.onSurface) {
    Row(Modifier.fillMaxWidth()) {
        Text(label, color = Muted, modifier = Modifier.weight(1f))
        Text(value, color = valueColor, fontWeight = FontWeight.Medium)
    }
}

@Composable
private fun BatteryBadge(s: NessoStatus) {
    val c = when { s.bat > 50 -> Good; s.bat > 20 -> Warn; else -> Bad }
    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(end = 4.dp)) {
        if (s.chg == 1) Icon(Icons.Rounded.BatteryChargingFull, null, tint = Warn, modifier = Modifier.size(18.dp))
        Text(if (s.bat >= 0) "${s.bat}%" else "–", color = c, fontWeight = FontWeight.SemiBold)
    }
}

@Composable
private fun BusyLine(vm: MainViewModel) {
    val busy by vm.busy.collectAsState()
    busy?.let {
        Row(verticalAlignment = Alignment.CenterVertically) {
            CircularProgressIndicator(Modifier.size(16.dp), strokeWidth = 2.dp)
            Spacer(Modifier.width(10.dp)); Text(it, color = Muted)
        }
    }
}

private fun fmtTime(epoch: Long, pattern: String = "HH:mm:ss") =
    DateTimeFormatter.ofPattern(pattern).withZone(ZoneId.systemDefault()).format(Instant.ofEpochSecond(epoch))

// ============================ NESSO ============================

@Composable
private fun DeviceTab(vm: MainViewModel, s: NessoStatus?) {
    Section("Stato") {
        if (s == null) { Text("In attesa dei dati…", color = Muted); return@Section }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                if (s.bat >= 0) "${s.bat}%" else "–", fontSize = 40.sp, fontWeight = FontWeight.Bold,
                color = when { s.bat > 50 -> Good; s.bat > 20 -> Warn; else -> Bad },
            )
            Spacer(Modifier.width(14.dp))
            Column {
                Text(if (s.chg == 1) "in carica (USB)" else "a batteria", fontWeight = FontWeight.Medium)
                Text("%.2f V".format(s.mv / 1000.0), color = Muted)
            }
        }
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        val drift = s.t - System.currentTimeMillis() / 1000
        InfoRow("Pagina", Proto.PAGES.getOrElse(s.pg) { "?" })
        InfoRow("Schermo", if (s.on == 1) "acceso" else "spento")
        InfoRow(
            "Ora sul Nesso", if (s.t > 0) fmtTime(s.t) else "–",
            if (abs(drift) > 120) Warn else MaterialTheme.colorScheme.onSurface,
        )
        InfoRow("Wi-Fi salvato", s.ssid.ifEmpty { "nessuno" })
        var taps by remember { mutableIntStateOf(0) }
        Box(Modifier.clickable(interactionSource = null, indication = null) { taps++ }) { InfoRow("Firmware", s.fw) }
        if (taps >= 7) Column(Modifier.fillMaxWidth()) {
            listOf(0xFF5BCEFA, 0xFFF5A9B8, 0xFFFFFFFF, 0xFFF5A9B8, 0xFF5BCEFA).forEach { Box(Modifier.fillMaxWidth().height(8.dp).background(Color(it))) }
            Text("I diritti trans sono diritti umani", Modifier.padding(top = 8.dp), fontWeight = FontWeight.Medium)
        }
    }

    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
        BigAction("Sincronizza ora", Icons.Rounded.Schedule, Modifier.weight(1f)) { vm.syncTime() }
        BigAction("Trova Nesso", Icons.Rounded.NotificationsActive, Modifier.weight(1f)) { vm.find() }
    }

    Section("Vai alla pagina", "Cambia la pagina mostrata sul Nesso (come premere KEY1)") {
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Proto.PAGES.forEachIndexed { i, p ->
                FilterChip(selected = s?.pg == i, onClick = { vm.goPage(i) }, label = { Text(p) })
            }
        }
    }

    Section("Spegni schermo dopo", "Risparmio batteria (il backlight del Nesso è solo acceso/spento)") {
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Proto.SCREEN_TIMEOUTS.forEachIndexed { i, l ->
                FilterChip(selected = s?.scr == i, onClick = { vm.setScreenTimeout(i) }, label = { Text(l) })
            }
        }
        TextButton(onClick = { vm.wake() }) { Text("Accendi lo schermo ora") }
    }

    Section("Telecomando TV", "Il LED IR del Nesso manda i codici di Samsung, LG, Sony, Panasonic, Hisense") {
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            FilledTonalButton(onClick = { vm.tv(true) }, modifier = Modifier.weight(1f)) {
                Icon(Icons.Rounded.Tv, null); Spacer(Modifier.width(6.dp)); Text("Accendi")
            }
            FilledTonalButton(onClick = { vm.tv(false) }, modifier = Modifier.weight(1f)) {
                Icon(Icons.Rounded.Tv, null); Spacer(Modifier.width(6.dp)); Text("Spegni")
            }
        }
    }

    Section("Rotazione automatica", "Se girando il Nesso lo schermo si capovolge al contrario, inverti il verso") {
        SwitchRow("Inverti in orizzontale (Companion)", s?.rl == -1) { vm.setRotation('l', it) }
        SwitchRow("Inverti in verticale (altre pagine)", s?.rp == -1) { vm.setRotation('p', it) }
    }
}

@Composable
private fun BigAction(label: String, icon: ImageVector, modifier: Modifier, onClick: () -> Unit) {
    Surface(
        color = Panel2, shape = RoundedCornerShape(18.dp),
        modifier = modifier.clip(RoundedCornerShape(18.dp)).clickable(onClick = onClick),
    ) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Icon(icon, null, tint = Accent)
            Text(label, fontWeight = FontWeight.Medium)
        }
    }
}

@Composable
private fun SwitchRow(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
        Text(label, modifier = Modifier.weight(1f))
        Switch(checked = checked, onCheckedChange = onChange)
    }
}

// ============================ WI-FI ============================

@Composable
private fun WifiTab(vm: MainViewModel, s: NessoStatus?, hasControl: Boolean) {
    val nets by vm.nets.collectAsState()
    val scanning by vm.scanning.collectAsState()
    val test by vm.wifiTest.collectAsState()
    val legacyStatus by vm.ble.wifiCfgStatus.collectAsState()
    var dialogFor by remember { mutableStateOf<WifiNet?>(null) }
    var manual by remember { mutableStateOf(false) }
    var confirmForget by remember { mutableStateOf(false) }

    Section("Rete del Nesso", "Serve per ora da internet (NTP) e meteo OpenWeatherMap") {
        if (hasControl) {
            Text(s?.ssid?.ifEmpty { "nessuna rete salvata" } ?: "…", style = MaterialTheme.typography.titleLarge, color = Accent)
            BusyLine(vm)
            test?.let { Text(it, color = if (it.startsWith("Connesso")) Good else Bad) }
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                FilledTonalButton(onClick = { vm.testWifi() }, enabled = !s?.ssid.isNullOrEmpty()) { Text("Prova connessione") }
                FilledTonalButton(onClick = { vm.ntp() }, enabled = !s?.ssid.isNullOrEmpty()) { Text("Ora da internet") }
                TextButton(onClick = { confirmForget = true }, enabled = !s?.ssid.isNullOrEmpty()) { Text("Dimentica", color = Bad) }
            }
        } else {
            Text(
                "Questo Nesso ha un firmware vecchio: da qui puoi solo impostare la rete. " +
                    "Aggiorna il firmware alla 1.5.0 per scansione, prova connessione e le altre funzioni.",
                color = Muted,
            )
            legacyStatus?.let { Text("Nesso: $it", color = Good) }
        }
    }

    if (hasControl) {
        Section("Reti viste dal Nesso", "Tocca una rete per salvarla sul Nesso") {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Button(onClick = { vm.scanWifi() }, enabled = !scanning) {
                    Icon(Icons.Rounded.Refresh, null); Spacer(Modifier.width(6.dp)); Text(if (scanning) "Cerco…" else "Cerca reti")
                }
                if (scanning) { Spacer(Modifier.width(12.dp)); CircularProgressIndicator(Modifier.size(20.dp), strokeWidth = 2.dp) }
            }
            nets.forEach { n ->
                Row(
                    Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).clickable { dialogFor = n }.padding(vertical = 10.dp, horizontal = 4.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    SignalBars(n.rssi)
                    Spacer(Modifier.width(12.dp))
                    Text(n.ssid, modifier = Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis,
                        fontWeight = if (n.ssid == s?.ssid) FontWeight.Bold else FontWeight.Normal,
                        color = if (n.ssid == s?.ssid) Accent else MaterialTheme.colorScheme.onSurface)
                    if (n.secure) Icon(Icons.Rounded.Lock, null, tint = Muted, modifier = Modifier.size(16.dp))
                    Text(" ${n.rssi}", color = Muted, style = MaterialTheme.typography.bodySmall)
                }
            }
            if (!scanning && nets.isEmpty()) Text("Nessuna scansione ancora.", color = Muted)
        }
    }

    OutlinedButton(onClick = { manual = true }, modifier = Modifier.fillMaxWidth()) { Text("Inserisci rete a mano (anche nascosta)") }
    Text(
        "Il Nesso N1 (ESP32-C6) si collega solo a reti a 2,4 GHz.",
        color = Muted, style = MaterialTheme.typography.bodySmall,
    )

    if (dialogFor != null || manual) {
        WifiDialog(
            preset = dialogFor,
            onDismiss = { dialogFor = null; manual = false },
            onSave = { ssid, pass -> vm.saveWifi(ssid, pass); dialogFor = null; manual = false },
        )
    }
    if (confirmForget) {
        AlertDialog(
            onDismissRequest = { confirmForget = false },
            title = { Text("Dimenticare la rete?") },
            text = { Text("Il Nesso torna alla rete scritta nel firmware (se c'è).") },
            confirmButton = { TextButton(onClick = { vm.forgetWifi(); confirmForget = false }) { Text("Dimentica", color = Bad) } },
            dismissButton = { TextButton(onClick = { confirmForget = false }) { Text("Annulla") } },
        )
    }
}

@Composable
private fun SignalBars(rssi: Int) {
    val lvl = when { rssi >= -55 -> 4; rssi >= -65 -> 3; rssi >= -75 -> 2; else -> 1 }
    Canvas(Modifier.size(20.dp)) {
        val bw = size.width / 5.5f
        for (i in 0 until 4) {
            val bh = size.height * (i + 1) / 4f
            drawRoundRect(
                if (i < lvl) Accent else Panel2,
                Offset(i * bw * 1.45f, size.height - bh), Size(bw, bh), CornerRadius(2f, 2f),
            )
        }
    }
}

@Composable
private fun WifiDialog(preset: WifiNet?, onDismiss: () -> Unit, onSave: (String, String) -> Unit) {
    var ssid by remember { mutableStateOf(preset?.ssid ?: "") }
    var pass by remember { mutableStateOf("") }
    var show by remember { mutableStateOf(false) }
    val open = preset != null && !preset.secure
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(preset?.ssid ?: "Rete Wi-Fi") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                if (preset == null) OutlinedTextField(ssid, { ssid = it }, label = { Text("Nome rete (SSID)") }, singleLine = true)
                if (!open) OutlinedTextField(
                    pass, { pass = it }, label = { Text("Password") }, singleLine = true,
                    visualTransformation = if (show) VisualTransformation.None else PasswordVisualTransformation(),
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password),
                    trailingIcon = {
                        IconButton(onClick = { show = !show }) {
                            Icon(if (show) Icons.Rounded.VisibilityOff else Icons.Rounded.Visibility, "Mostra")
                        }
                    },
                ) else Text("Rete aperta, senza password.", color = Muted)
            }
        },
        confirmButton = {
            TextButton(onClick = { onSave(ssid.trim(), pass) }, enabled = ssid.isNotBlank() && (open || pass.isEmpty() || pass.length >= 8)) {
                Text("Salva sul Nesso")
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Annulla") } },
    )
}

// ============================ METEO ============================

@Composable
private fun WeatherTab(vm: MainViewModel, s: NessoStatus?, withLocation: (() -> Unit) -> Unit) {
    val w by vm.weather.collectAsState()
    val busy by vm.weatherBusy.collectAsState()

    Section(
        "Meteo dal telefono",
        "Il telefono prende posizione e meteo (Open-Meteo, gratis e senza chiave) e li manda alla pagina METEO del Nesso: ora, prossime 12 ore e 5 giorni. Non servono né Wi-Fi né GPS sul Nesso.",
    ) {
        Button(onClick = { withLocation { vm.pushPhoneWeather() } }, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
            if (busy) CircularProgressIndicator(Modifier.size(18.dp), strokeWidth = 2.dp, color = MaterialTheme.colorScheme.onPrimary)
            else Icon(Icons.Rounded.Cloud, null)
            Spacer(Modifier.width(8.dp)); Text("Manda meteo al Nesso")
        }
        w?.let { wx ->
            Row(verticalAlignment = Alignment.Bottom) {
                Text("${wx.temp.roundToInt()}°", fontSize = 44.sp, fontWeight = FontWeight.Bold)
                Spacer(Modifier.width(12.dp))
                Column(Modifier.padding(bottom = 8.dp)) {
                    Text(wx.description.replaceFirstChar { it.uppercase() }, fontWeight = FontWeight.Medium)
                    Text("percepita ${wx.feels.roundToInt()}° · umidità ${wx.hum.roundToInt()}% · vento ${wx.wind.roundToInt()} km/h", color = Muted, style = MaterialTheme.typography.bodySmall)
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                wx.forecast.forEach { (t, temp, code) ->
                    Surface(color = Panel2, shape = RoundedCornerShape(12.dp), modifier = Modifier.weight(1f)) {
                        Column(Modifier.padding(vertical = 8.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                            Text(fmtTime(t, "HH:mm"), color = Muted, style = MaterialTheme.typography.labelSmall)
                            Text("${temp.roundToInt()}°", fontWeight = FontWeight.SemiBold)
                            Text(Weather.describe(code), color = Muted, style = MaterialTheme.typography.labelSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                    }
                }
            }
            HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
            wx.days.forEachIndexed { i, d ->
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(if (i == 0) "Oggi" else fmtTime(d.time, "EEE d").replaceFirstChar { it.uppercase() }, modifier = Modifier.width(72.dp),
                        color = if (i == 0) Accent else MaterialTheme.colorScheme.onSurface)
                    Text(Weather.describe(d.code), color = Muted, modifier = Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis,
                        style = MaterialTheme.typography.bodySmall)
                    if (d.rain >= 20) Text("${d.rain}%  ", color = Color(0xFF60A5FA), style = MaterialTheme.typography.bodySmall)
                    Text("${d.min.roundToInt()}° / ", color = Color(0xFF60A5FA))
                    Text("${d.max.roundToInt()}°", fontWeight = FontWeight.SemiBold)
                }
            }
        }
    }

    Section("Sul Nesso", "Con il Wi-Fi impostato il Nesso scarica il meteo da solo (Open-Meteo, senza chiave) quando apri la pagina METEO e i dati hanno più di 30 minuti.") {
        InfoRow("Posizione", when { s?.gps == 1 -> "GPS"; s?.loc == 1 -> "dal telefono"; else -> "nessuna" },
            if (s?.gps == 1 || s?.loc == 1) Good else Warn)
        InfoRow("Wi-Fi", s?.ssid?.ifEmpty { "non impostato" } ?: "…", if (s?.ssid.isNullOrEmpty()) Muted else Good)
        InfoRow("Dati meteo", if (s?.wx == 1) "presenti" else "nessuno", if (s?.wx == 1) Good else Muted)
        BusyLine(vm)
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            FilledTonalButton(onClick = { vm.nessoWeatherRefresh() }, enabled = !s?.ssid.isNullOrEmpty() && (s?.gps == 1 || s?.loc == 1)) { Text("Aggiorna dal Nesso") }
            TextButton(onClick = { vm.goPage(Proto.PAGE_WEATHER) }) { Text("Mostra pagina") }
        }
    }
}

// ============================ COMPANION ============================

@Composable
private fun CompanionTab(vm: MainViewModel, s: NessoStatus?, withLocation: (() -> Unit) -> Unit) {
    val on by vm.companion.collectAsState()
    var text by rememberSaveable { mutableStateOf("") }
    var emo by rememberSaveable { mutableIntStateOf(0) }

    Section("Companion dal telefono") {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text("Tieni viva la faccia senza PC", fontWeight = FontWeight.Medium)
                Text(
                    "Finché l'app è aperta, la pagina COMPANION mostra occhioni, meteo e feste anche senza l'app Desktop Companion sul PC.",
                    color = Muted, style = MaterialTheme.typography.bodySmall,
                )
            }
            Spacer(Modifier.width(10.dp))
            Switch(checked = on, onCheckedChange = { v -> if (v) withLocation { vm.setCompanion(true) } else vm.setCompanion(false) })
        }
        val src = when { s?.pc == 1 -> "collegato al PC" to Good; s?.tel == 1 -> "collegato al telefono" to Good; else -> "non collegato" to Muted }
        InfoRow("Companion", src.first, src.second)
        TextButton(onClick = { vm.goPage(Proto.PAGE_COMPANION) }) { Text("Mostra la pagina COMPANION") }
    }

    Section("Fagli dire qualcosa", "Compare nella nuvoletta sopra gli occhi") {
        OutlinedTextField(
            text, { if (it.length <= 60) text = it }, label = { Text("Frase") }, singleLine = true, modifier = Modifier.fillMaxWidth(),
            trailingIcon = {
                IconButton(onClick = { vm.companionSay(Proto.EMOTIONS[emo].first, text); text = "" }, enabled = text.isNotBlank()) {
                    Icon(Icons.AutoMirrored.Rounded.Send, "Invia")
                }
            },
        )
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Proto.EMOTIONS.forEachIndexed { i, (_, label) -> FilterChip(selected = emo == i, onClick = { emo = i }, label = { Text(label) }) }
        }
    }

    Section("Umore di fondo") {
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            listOf("none" to "Normale", "bored" to "Annoiato", "sleepy" to "Assonnato").forEach { (k, l) ->
                FilledTonalButton(onClick = { vm.companionMood(k) }) { Text(l) }
            }
        }
    }

    Section("Prova le animazioni meteo") {
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Proto.WEATHER_ANIMS.forEach { (k, l) ->
                OutlinedButton(onClick = { vm.companionWeatherAnim(k) }, contentPadding = PaddingValues(horizontal = 14.dp)) { Text(l) }
            }
        }
    }
}
