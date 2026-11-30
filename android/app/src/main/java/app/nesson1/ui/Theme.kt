package app.nesson1.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

// Colori presi dal firmware: fondo grigio-bluastro scuro e accento ciano (COL_BG / COL_ACCENT)
val Accent = Color(0xFF22D3EE)
val Bg = Color(0xFF12161C)
val Panel = Color(0xFF1B222B)
val Panel2 = Color(0xFF232C37)
val Muted = Color(0xFF8B98A8)
val Good = Color(0xFF4ADE80)
val Warn = Color(0xFFFBBF24)
val Bad = Color(0xFFF87171)

private val scheme = darkColorScheme(
    primary = Accent,
    onPrimary = Color(0xFF032830),
    primaryContainer = Color(0xFF0E3A44),
    onPrimaryContainer = Color(0xFFB8F3FC),
    secondary = Color(0xFFA5B4C6),
    secondaryContainer = Panel2,
    onSecondaryContainer = Color(0xFFE2E8F0),
    background = Bg,
    onBackground = Color(0xFFE6EBF1),
    surface = Bg,
    onSurface = Color(0xFFE6EBF1),
    surfaceVariant = Panel,
    onSurfaceVariant = Muted,
    surfaceContainer = Panel,
    surfaceContainerLow = Panel,
    surfaceContainerHigh = Panel2,
    surfaceContainerHighest = Panel2,
    outline = Color(0xFF3A4654),
    outlineVariant = Color(0xFF2A333E),
    error = Bad,
)

@Composable
fun NessoTheme(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = scheme, typography = Typography(), content = content)
}
