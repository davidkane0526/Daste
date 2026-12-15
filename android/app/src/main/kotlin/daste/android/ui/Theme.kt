package daste.android.ui

import android.os.Build
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext

private val Brand = Color(0xFF3D5AFE)

@Composable
fun DasteTheme(content: @Composable () -> Unit) {
    val dark = isSystemInDarkTheme()
    val context = LocalContext.current
    val scheme = when {
        Build.VERSION.SDK_INT >= 31 -> if (dark) dynamicDarkColorScheme(context) else dynamicLightColorScheme(context)
        dark -> darkColorScheme(primary = Color(0xFFB9C3FF), secondary = Color(0xFFC3C5DD))
        else -> lightColorScheme(primary = Brand, secondary = Color(0xFF5B5D72))
    }
    MaterialTheme(colorScheme = scheme, content = content)
}

/** Status dot colours stay meaningful under any dynamic palette. */
object StatusColors {
    val online = Color(0xFF2E7D32)
    val busy = Color(0xFFF9A825)
    val problem = Color(0xFFC62828)
    val idle = Color(0xFF9E9E9E)
}
