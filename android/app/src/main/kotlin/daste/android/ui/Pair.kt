package daste.android.ui

import android.content.ClipboardManager
import android.content.Context
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material.icons.outlined.ContentPaste
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import daste.android.DasteApp
import daste.android.Peer
import daste.android.SyncService
import daste.sync.Invite
import daste.sync.LiveMode
import daste.sync.Pairing
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.IOException
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import javax.net.ssl.SSLException

private sealed interface PairState {
    data object Idle : PairState
    data object Working : PairState
    data class Failed(val reason: String) : PairState
}

@Composable
fun PairScreen(onDone: () -> Unit) {
    val context = LocalContext.current
    val app = context.applicationContext as DasteApp
    val scope = rememberCoroutineScope()
    var code by rememberSaveable { mutableStateOf("") }
    var state by remember { mutableStateOf<PairState>(PairState.Idle) }
    var confirmReplace by remember { mutableStateOf(false) }
    val invite = remember(code) { Invite.decode(code) }
    val current = remember { app.settings.peer() }

    fun pair(inv: Invite) {
        state = PairState.Working
        scope.launch {
            val failure = withContext(Dispatchers.IO) {
                try {
                    val (local, credential) = app.identity.load()
                    app.store.localId = local.id
                    Pairing.join(inv, local, credential, commitTrust = { pc ->
                        // Nothing queued for the old PC may reach the new one.
                        app.store.dropOutbox()
                        app.settings.savePeer(Peer(
                            identity = pc,
                            mode = inv.mode,
                            relayHost = if (inv.relay) inv.address else null,
                            relayPort = if (inv.relay) inv.port else 0,
                            relayKey = if (inv.relay) inv.relayKey else null,
                            directHost = if (inv.relay) null else inv.address,
                            directPort = if (inv.relay) 0 else inv.port,
                            pairedAt = System.currentTimeMillis(),
                        ))
                    })
                    null
                } catch (e: Pairing.Denied) {
                    "电脑没有接受这个邀请码。它可能已经用过、过期了，或电脑上取消了邀请。请在电脑上重新生成一个。"
                } catch (e: SSLException) {
                    "加密握手失败：连上的不是生成这个邀请码的电脑。请确认邀请码是最新的。"
                } catch (e: IOException) {
                    when (e.message) {
                        "inviter is not waiting on the relay" -> "电脑现在没在等配对。请让电脑上的邀请窗口保持打开再试。"
                        "relay unavailable" -> "连不上中转服务器，请检查手机网络。"
                        else -> if (inv.relay) "连不上中转服务器或电脑，请检查网络后再试。"
                        else "连不上电脑 ${inv.address}。直连邀请码需要手机和电脑在同一个 Tailscale 或局域网里。"
                    }
                } catch (e: Exception) {
                    "配对没有完成，请重试。"
                }
            }
            if (failure == null) {
                app.settings.syncEnabled = true
                SyncService.start(context, SyncService.ACTION_RECONNECT)
                onDone()
            } else state = PairState.Failed(failure)
        }
    }

    PairContent(
        code = code,
        onCodeChange = { code = it.take(600); if (state is PairState.Failed) state = PairState.Idle },
        working = state is PairState.Working,
        failure = (state as? PairState.Failed)?.reason,
        onPaste = {
            val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
            cm.primaryClip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(context)?.toString()?.let { code = it.trim().take(600) }
        },
        onSubmit = { if (current != null) confirmReplace = true else invite?.let(::pair) },
        onBack = onDone,
    )

    if (confirmReplace) {
        AlertDialog(
            onDismissRequest = { confirmReplace = false },
            title = { Text("换一台电脑？") },
            text = { Text("手机一次只配对一台电脑。继续会替换现在这台，还没发出去的内容不会再发。") },
            confirmButton = { TextButton(onClick = { confirmReplace = false; invite?.let(::pair) }) { Text("继续配对") } },
            dismissButton = { TextButton(onClick = { confirmReplace = false }) { Text("取消") } },
        )
    }
}

/** Stateless pairing form. */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalLayoutApi::class)
@Composable
fun PairContent(
    code: String,
    onCodeChange: (String) -> Unit,
    working: Boolean,
    failure: String?,
    onPaste: () -> Unit,
    onSubmit: () -> Unit,
    onBack: () -> Unit,
) {
    val invite = remember(code) { Invite.decode(code) }
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("配对电脑") },
                navigationIcon = { IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Outlined.ArrowBack, contentDescription = "返回") } },
            )
        },
    ) { padding ->
        Column(
            Modifier.fillMaxSize().padding(padding).consumeWindowInsets(padding).imePadding().verticalScroll(rememberScrollState()).padding(horizontal = 16.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            Text(
                "在电脑上的 Daste 里打开设备同步，生成邀请码，把整段文字粘贴到下面。",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            OutlinedTextField(
                value = code,
                onValueChange = onCodeChange,
                label = { Text("邀请码") },
                placeholder = { Text("DASTE2|… 或 DASTE3|…") },
                textStyle = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace),
                minLines = 3,
                maxLines = 6,
                isError = code.isNotBlank() && invite == null,
                supportingText = if (code.isNotBlank() && invite == null) {
                    { Text("看不懂这个邀请码，或者它已经过期了") }
                } else null,
                modifier = Modifier.fillMaxWidth(),
            )
            OutlinedButton(onClick = onPaste) {
                Icon(Icons.Outlined.ContentPaste, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(8.dp))
                Text("从剪贴板粘贴")
            }

            if (invite != null) InvitePreview(invite)

            if (failure != null) {
                Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.errorContainer)) {
                    Text(failure, Modifier.padding(14.dp), color = MaterialTheme.colorScheme.onErrorContainer, style = MaterialTheme.typography.bodyMedium)
                }
            }

            Button(
                onClick = onSubmit,
                enabled = invite != null && !working,
                modifier = Modifier.fillMaxWidth().height(52.dp),
            ) {
                if (working) {
                    CircularProgressIndicator(Modifier.size(20.dp), strokeWidth = 2.dp, color = MaterialTheme.colorScheme.onPrimary)
                    Spacer(Modifier.width(10.dp))
                    Text("正在配对…")
                } else Text("配对")
            }
            Text(
                "配对后，手机和这台电脑会互相记住对方的证书，以后只和它加密通信。邀请码只能用一次。",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Spacer(Modifier.height(16.dp))
        }
    }

}

@Composable
private fun InvitePreview(invite: Invite) {
    val expires = SimpleDateFormat("M月d日 HH:mm", Locale.CHINA).format(Date(invite.expires * 1000))
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            PreviewRow("连接方式", if (invite.relay) "经中转服务器 ${invite.address}" else "直连 ${invite.address}")
            PreviewRow("同步内容", modeLabel(invite.mode))
            PreviewRow("电脑编号", invite.inviter.id.take(8))
            PreviewRow("有效期到", expires)
        }
    }
}

@Composable
private fun PreviewRow(label: String, value: String) {
    Row {
        Text(label, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.width(76.dp).alignByBaseline())
        Text(value, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f).alignByBaseline())
    }
}

fun modeLabel(mode: LiveMode) = when (mode) {
    LiveMode.TEXT -> "文字"
    LiveMode.TEXT_AND_IMAGES -> "文字和图片"
    LiveMode.TEXT_IMAGES_RICH -> "文字、图片和格式文字"
}
