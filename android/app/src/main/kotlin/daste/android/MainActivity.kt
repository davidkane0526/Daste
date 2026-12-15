package daste.android

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.core.content.ContextCompat
import daste.android.ui.DasteTheme
import daste.android.ui.HomeScreen
import daste.android.ui.PairScreen
import daste.android.ui.SettingsScreen

class MainActivity : ComponentActivity() {
    private val askNotifications = registerForActivityResult(ActivityResultContracts.RequestPermission()) {}

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        SyncService.createChannel(this)
        setContent {
            DasteTheme {
                var screen by rememberSaveable { mutableStateOf("home") }
                BackHandler(enabled = screen != "home") { screen = "home" }
                when (screen) {
                    "pair" -> PairScreen(onDone = { screen = "home" })
                    "settings" -> SettingsScreen(onBack = { screen = "home" }, onPair = { screen = "pair" })
                    else -> HomeScreen(onPair = { screen = "pair" }, onSettings = { screen = "settings" })
                }
            }
        }
    }

    override fun onStart() {
        super.onStart()
        SyncService.start(this)
        val app = application as DasteApp
        if (Build.VERSION.SDK_INT >= 33 && app.settings.peer() != null &&
            ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            askNotifications.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
    }
}
