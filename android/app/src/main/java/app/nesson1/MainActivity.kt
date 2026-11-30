package app.nesson1

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.core.content.ContextCompat
import app.nesson1.ui.App
import app.nesson1.ui.NessoTheme

class MainActivity : ComponentActivity() {
    private val vm: MainViewModel by viewModels()

    private var afterPermission: (() -> Unit)? = null
    private val permLauncher = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { res ->
        if (res.values.all { it }) afterPermission?.invoke()
        afterPermission = null
    }

    private val blePerms: Array<String>
        get() = if (Build.VERSION.SDK_INT >= 31)
            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        else arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)

    private val locPerms = arrayOf(Manifest.permission.ACCESS_COARSE_LOCATION, Manifest.permission.ACCESS_FINE_LOCATION)

    private fun granted(p: Array<String>) = p.all { ContextCompat.checkSelfPermission(this, it) == PackageManager.PERMISSION_GRANTED }

    /** Esegue [action] dopo aver ottenuto i permessi (subito se gia' concessi). */
    private fun withPerms(perms: Array<String>, action: () -> Unit) {
        if (granted(perms)) action()
        else { afterPermission = action; permLauncher.launch(perms) }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            NessoTheme {
                App(
                    vm = vm,
                    withBle = { withPerms(blePerms, it) },
                    withLocation = { action ->
                        // basta la posizione approssimativa: se l'utente concede solo quella va bene
                        if (ContextCompat.checkSelfPermission(this, Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED) action()
                        else { afterPermission = action; permLauncher.launch(arrayOf(Manifest.permission.ACCESS_COARSE_LOCATION)) }
                    },
                )
            }
        }
        // riconnessione automatica all'ultimo Nesso usato
        if (savedInstanceState == null && granted(blePerms) && vm.ble.conn.value == NessoBle.Conn.IDLE) {
            vm.ble.connectLast()
        }
    }
}
