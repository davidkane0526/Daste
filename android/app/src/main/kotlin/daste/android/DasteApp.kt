package daste.android

import android.app.Application
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.os.Handler
import android.os.Looper
import androidx.core.content.FileProvider
import daste.sync.RouteKind
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import java.io.File

enum class Phase { NOT_PAIRED, OFF, CONNECTING, ONLINE, RETRYING }

data class SyncStatus(
    val phase: Phase,
    val route: RouteKind? = null,
    /** Plain-language reason for the last failure, shown while retrying. */
    val problem: String? = null,
    val lastContact: Long = 0,
)

class DasteApp : Application() {
    lateinit var identity: Identity; private set
    lateinit var settings: Settings; private set
    lateinit var store: Store; private set

    private val _status = MutableStateFlow(SyncStatus(Phase.NOT_PAIRED))
    val status: StateFlow<SyncStatus> = _status
    private val main = Handler(Looper.getMainLooper())

    override fun onCreate() {
        super.onCreate()
        instance = this
        identity = Identity(this)
        settings = Settings(this)
        store = Store(this) { row -> main.post { onReceived(row) } }
        store.localId = getSharedPreferences("identity", MODE_PRIVATE).getString("id", null).orEmpty()
        _status.value = SyncStatus(if (settings.peer() == null) Phase.NOT_PAIRED else if (settings.syncEnabled) Phase.CONNECTING else Phase.OFF)
    }

    fun setStatus(s: SyncStatus) { _status.value = s }

    private fun onReceived(row: ClipRow) {
        if (settings.receiveToClipboard) copyToClipboard(row)
    }

    /** Puts a history item on the phone's clipboard. */
    fun copyToClipboard(row: ClipRow): Boolean {
        val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        val clip = when {
            row.text != null -> ClipData.newPlainText("Daste", row.text.replace("\r\n", "\n"))
            row.image != null && row.image.isFile -> ClipData.newUri(contentResolver, "Daste", imageUri(row.image))
            else -> return false
        }
        cm.setPrimaryClip(clip)
        return true
    }

    fun imageUri(file: File) = FileProvider.getUriForFile(this, "$packageName.files", file)

    /** True for clipboard content this app put there itself (a received image). */
    fun isOwnUri(uri: android.net.Uri) = uri.authority == "$packageName.files"

    companion object {
        lateinit var instance: DasteApp; private set
    }
}
