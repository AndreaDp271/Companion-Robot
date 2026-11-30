@file:OptIn(ExperimentalLayoutApi::class)

package app.nesson1.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.Send
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import app.nesson1.Geo
import app.nesson1.LoraMsg
import app.nesson1.LoraNode
import app.nesson1.MainViewModel
import app.nesson1.Mesh
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.roundToInt

private fun ago(ms: Long): String {
    val s = (System.currentTimeMillis() - ms) / 1000
    return when { s < 60 -> "${s}s fa"; s < 3600 -> "${s / 60} min fa"; s < 86400 -> "${s / 3600} h fa"; else -> "${s / 86400} g fa" }
}
private fun rssiColor(r: Int) = when { r > -90 -> Good; r > -105 -> Warn; r > -115 -> Color(0xFFFB923C); else -> Bad }
private val NODE_COLORS = listOf(Color(0xFF60A5FA), Color(0xFFF472B6), Color(0xFFA3E635), Color(0xFFFBBF24), Color(0xFFC084FC), Color(0xFF34D399))

@Composable
internal fun LoraTab(vm: MainViewModel) {
    DisposableEffect(Unit) { vm.loraWatch(true); onDispose { vm.loraWatch(false) } }
    val stat by vm.loraStat.collectAsState()
    val chans by vm.loraChans.collectAsState()
    val nodes by vm.loraNodes.collectAsState()
    val msgs by vm.loraMsgs.collectAsState()
    val phone by vm.phoneLoc.collectAsState()
    var sendCh by rememberSaveable { mutableStateOf(-1) }
    val ch = if (sendCh >= 0 && chans.any { it.idx == sendCh }) sendCh else (stat?.sendCh ?: 0)

    // ---------------- chat ----------------
    Section("Chat Meshtastic", stat?.let { "${it.preset} · ${"%.3f".format(it.freq)} MHz · io sono ${it.myShort} (${it.myIdHex})" }) {
        if (stat?.ok == false) Text("La radio LoRa del Nesso non risponde (antenna collegata?)", color = Bad)
        if (msgs.isEmpty()) Text("Nessun messaggio ancora. Resta su questa scheda: il Nesso ascolta e ti mostra quello che passa.", color = Muted)
        msgs.takeLast(30).forEach { m -> ChatBubble(m, chans.firstOrNull { it.idx == m.ch }?.name) }
        if (chans.size > 1) {
            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                chans.forEach { c -> FilterChip(selected = ch == c.idx, onClick = { sendCh = c.idx }, label = { Text(c.name) }) }
            }
        }
        var text by rememberSaveable { mutableStateOf("") }
        OutlinedTextField(
            text, { if (it.length <= 200) text = it }, modifier = Modifier.fillMaxWidth(),
            label = { Text("Messaggio su ${chans.firstOrNull { it.idx == ch }?.name ?: "canale"}") },
            supportingText = { Text("${text.length}/200 · va a tutti i nodi del canale") },
            trailingIcon = {
                IconButton(onClick = { vm.loraSend(ch, text); text = "" }, enabled = text.isNotBlank() && stat != null) {
                    Icon(Icons.AutoMirrored.Rounded.Send, "Invia")
                }
            },
        )
    }

    // ---------------- nodi ----------------
    val sorted = nodes.values.sortedByDescending { it.heardAt }
    Section("Nodi sentiti (${nodes.size})", "Dal più recente. Distanza dalla posizione del telefono.") {
        val withPos = sorted.filter { it.pos }
        if (withPos.isNotEmpty()) {
            val pts = withPos.map { it.lat to it.lon } + listOfNotNull(phone)
            val dens = LocalDensity.current.density
            val wPx = (LocalConfiguration.current.screenWidthDp - 64) * dens
            val z = fitZoom(pts, wPx, 230 * dens, 256f * dens / 2f)
            val c = phone ?: (pts.sumOf { it.first } / pts.size to pts.sumOf { it.second } / pts.size)
            OsmMap(
                c.first, c.second, null, startZoom = z, showCenter = phone != null,
                markers = withPos.mapIndexed { i, n -> MapMarker(n.lat, n.lon, n.short, NODE_COLORS[i % NODE_COLORS.size]) },
            )
        }
        if (sorted.isEmpty()) Text("Ancora nessuno. Con MediumFast i nodi si annunciano ogni qualche minuto.", color = Muted)
        sorted.forEachIndexed { i, n ->
            if (i > 0) HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
            NodeRow(n, phone)
        }
    }

    // ---------------- radio ----------------
    Section("Radio", "In Italia regione EU_868. Il preset deve essere lo stesso della mesh della tua zona.") {
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Mesh.PRESETS.forEachIndexed { i, p -> FilterChip(selected = stat?.presetIdx == i, onClick = { vm.loraPreset(i) }, label = { Text(p) }) }
        }
        stat?.let { s ->
            InfoRow("Pacchetti / messaggi", "${s.pkts} / ${s.msgs}")
            InfoRow("Altri canali (non letti)", s.other.toString(), Muted)
            InfoRow("Errori CRC", s.crc.toString(), if (s.crc > 0) Warn else Muted)
            InfoRow("Trasmissione nell'ultima ora", "%.2f %% (max 10%%)".format(s.duty), if (s.duty > 8) Warn else MaterialTheme.colorScheme.onSurface)
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { vm.loraScan() }) { Text("Trova il preset (3 min)") }
            var rename by remember { mutableStateOf(false) }
            OutlinedButton(onClick = { rename = true }, enabled = stat != null) { Text("Il mio nome") }
            if (rename && stat != null) NameDialog(stat!!.myLong, stat!!.myShort, { rename = false }) { l, s -> vm.loraName(l, s); rename = false }
        }
    }

    // ---------------- canali ----------------
    Section("Canali", "Il canale 0 è quello pubblico del preset. Aggiungi i canali della community con nome e chiave (PSK base64).") {
        var addSlot by remember { mutableStateOf(-1) }
        chans.forEach { c ->
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(c.name, fontWeight = FontWeight.Medium, color = if (c.idx == stat?.sendCh) Accent else MaterialTheme.colorScheme.onSurface)
                    Text("canale ${c.idx} · hash ${c.hash}" + if (c.idx == stat?.sendCh) " · predefinito per l'invio" else "", color = Muted, style = MaterialTheme.typography.bodySmall)
                }
                if (c.idx != stat?.sendCh) TextButton(onClick = { vm.loraSendChannel(c.idx) }) { Text("Usa") }
                if (c.idx > 0) IconButton(onClick = { vm.loraDelChannel(c.idx) }) { Icon(Icons.Rounded.Delete, "Togli", tint = Bad) }
            }
        }
        val free = (1..3).firstOrNull { s -> chans.none { it.idx == s } }
        if (free != null) FilledTonalButton(onClick = { addSlot = free }) { Text("Aggiungi canale") }
        if (addSlot > 0) ChannelDialog({ addSlot = -1 }) { name, psk -> vm.loraAddChannel(addSlot, name, psk); addSlot = -1 }
    }
}

@Composable
private fun ChatBubble(m: LoraMsg, chName: String?) {
    val time = SimpleDateFormat("HH:mm", Locale.ITALY).format(Date(m.at * 1000))
    Row(Modifier.fillMaxWidth(), horizontalArrangement = if (m.mine) Arrangement.End else Arrangement.Start) {
        Surface(
            color = if (m.mine) Color(0xFF0E3A44) else Panel2,
            shape = RoundedCornerShape(14.dp, 14.dp, if (m.mine) 4.dp else 14.dp, if (m.mine) 14.dp else 4.dp),
            modifier = Modifier.widthIn(max = 290.dp),
        ) {
            Column(Modifier.padding(horizontal = 12.dp, vertical = 8.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(if (m.mine) "io" else m.name, color = if (m.mine) Accent else Good, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.labelMedium)
                    Spacer(Modifier.width(8.dp))
                    Text(time + (chName?.let { " · $it" } ?: ""), color = Muted, style = MaterialTheme.typography.labelSmall)
                }
                Text(m.text)
                Text(
                    if (m.mine) (if (m.relayed) "ripetuto da un nodo ✓" else "inviato") else "${m.rssi} dBm",
                    color = if (m.mine) (if (m.relayed) Good else Muted) else rssiColor(m.rssi), style = MaterialTheme.typography.labelSmall,
                )
            }
        }
    }
}

@Composable
private fun NodeRow(n: LoraNode, phone: Pair<Double, Double>?) {
    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(vertical = 2.dp)) {
        Box(Modifier.size(44.dp), contentAlignment = Alignment.Center) {
            Surface(color = Panel2, shape = RoundedCornerShape(10.dp)) {
                Text(n.short, color = Accent, fontWeight = FontWeight.Bold, modifier = Modifier.padding(horizontal = 6.dp, vertical = 8.dp), maxLines = 1)
            }
        }
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(n.long.ifEmpty { n.idHex }, fontWeight = FontWeight.Medium, maxLines = 1, overflow = TextOverflow.Ellipsis)
            val bits = buildList {
                add("${n.rssi} dBm · SNR ${n.snr}")
                if (n.hops >= 0) add(if (n.hops == 0) "diretto" else "${n.hops} hop")
                if (n.bat in 1..100) add("batt ${n.bat}%") else if (n.bat > 100) add("alimentato")
            }
            Text(bits.joinToString(" · "), color = rssiColor(n.rssi), style = MaterialTheme.typography.bodySmall)
        }
        Column(horizontalAlignment = Alignment.End) {
            Text(ago(n.heardAt), color = Muted, style = MaterialTheme.typography.labelSmall)
            if (n.pos && phone != null) {
                val d = Geo.distance(phone.first, phone.second, n.lat, n.lon)
                Text(if (d < 1000) "${d.roundToInt()} m" else "%.1f km".format(d / 1000), fontWeight = FontWeight.Medium)
            } else if (n.pos) Text("posizione", color = Muted, style = MaterialTheme.typography.labelSmall)
        }
    }
}

@Composable
private fun ChannelDialog(onDismiss: () -> Unit, onSave: (String, String) -> Unit) {
    var name by remember { mutableStateOf("") }
    var psk by remember { mutableStateOf("AQ==") }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Aggiungi canale") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                OutlinedTextField(name, { if (it.length <= 11) name = it }, label = { Text("Nome del canale (es. Veneto)") }, singleLine = true)
                OutlinedTextField(psk, { psk = it.trim() }, label = { Text("Chiave PSK (base64)") }, singleLine = true)
                Text("La trovi nell'app Meshtastic: Canali > canale > Chiave. AQ== è la chiave pubblica di default; le chiavi private sono di 16 o 32 byte.",
                    color = Muted, style = MaterialTheme.typography.bodySmall)
            }
        },
        confirmButton = { TextButton(onClick = { onSave(name, psk) }, enabled = name.isNotBlank()) { Text("Salva sul Nesso") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Annulla") } },
    )
}

@Composable
private fun NameDialog(long0: String, short0: String, onDismiss: () -> Unit, onSave: (String, String) -> Unit) {
    var long by remember { mutableStateOf(long0) }
    var short by remember { mutableStateOf(short0) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Nome del Nesso nella mesh") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                OutlinedTextField(long, { if (it.length <= 24) long = it }, label = { Text("Nome lungo") }, singleLine = true)
                OutlinedTextField(short, { if (it.length <= 4) short = it }, label = { Text("Sigla (max 4)") }, singleLine = true)
                Text("Lo vedono gli altri nodi. Salvandolo, il Nesso trasmette subito il suo biglietto da visita (NodeInfo).", color = Muted, style = MaterialTheme.typography.bodySmall)
            }
        },
        confirmButton = { TextButton(onClick = { onSave(long, short) }, enabled = long.isNotBlank() && short.isNotBlank()) { Text("Salva") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Annulla") } },
    )
}
