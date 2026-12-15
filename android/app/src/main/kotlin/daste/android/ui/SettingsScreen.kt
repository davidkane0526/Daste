package daste.android.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import daste.android.DasteApp
import daste.android.Settings
import daste.android.SyncService

@Composable
fun SettingsScreen(onBack: () -> Unit, onPair: () -> Unit) {
    val context = LocalContext.current
    val app = context.applicationContext as DasteApp
    var refresh by remember { mutableIntStateOf(0) }
    val peer = remember(refresh) { app.settings.peer() }
    var sync by remember { mutableStateOf(app.settings.syncEnabled) }
    var toClipboard by remember { mutableStateOf(app.settings.receiveToClipboard) }
    var confirmUnpair by remember { mutableStateOf(false) }
    var confirmClear by remember { mutableStateOf(false) }
    var editRoutes by remember { mutableStateOf(false) }
    val localId = remember { context.getSharedPreferences("identity", 0).getString("id", null) }

    SettingsContent(
        peer = peer,
        sync = sync,
        toClipboard = toClipboard,
        localId = localId,
        version = versionName(context),
        onBack = onBack,
        onPair = onPair,
        onSyncChange = {
            sync = it; app.settings.syncEnabled = it
            if (it) SyncService.start(context) else { SyncService.stop(context); app.setStatus(app.status.value.copy(phase = daste.android.Phase.OFF, problem = null)) }
        },
        onClipboardChange = { toClipboard = it; app.settings.receiveToClipboard = it },
        onEditRoutes = { editRoutes = true },
        onUnpair = { confirmUnpair = true },
        onClear = { confirmClear = true },
    )

    if (confirmUnpair) {
        AlertDialog(
            onDismissRequest = { confirmUnpair = false },
            title = { Text("解除配对？") },
            text = { Text("手机会忘记这台电脑，还没发出去的内容不再发送。电脑那边也请在 Daste 里移除这台手机。") },
            confirmButton = {
                TextButton(onClick = {
                    confirmUnpair = false
                    SyncService.stop(context)
                    app.store.dropOutbox()
                    app.settings.forgetPeer()
                    app.setStatus(daste.android.SyncStatus(daste.android.Phase.NOT_PAIRED))
                    refresh++
                }) { Text("解除配对", color = MaterialTheme.colorScheme.error) }
            },
            dismissButton = { TextButton(onClick = { confirmUnpair = false }) { Text("取消") } },
        )
    }
    if (confirmClear) {
        AlertDialog(
            onDismissRequest = { confirmClear = false },
            title = { Text("清空历史？") },
            text = { Text("手机上的记录会被删除，电脑上的不受影响。还在等待发送的会保留。") },
            confirmButton = { TextButton(onClick = { confirmClear = false; app.store.clearHistory() }) { Text("清空") } },
            dismissButton = { TextButton(onClick = { confirmClear = false }) { Text("取消") } },
        )
    }
    if (editRoutes && peer != null) {
        RoutesDialog(peer, onDismiss = { editRoutes = false }) { updated ->
            app.settings.saveRoutes(updated)
            editRoutes = false
            refresh++
            SyncService.start(context, SyncService.ACTION_RECONNECT)
        }
    }
}

/** Stateless settings page. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SettingsContent(
    peer: daste.android.Peer?,
    sync: Boolean,
    toClipboard: Boolean,
    localId: String?,
    version: String,
    onBack: () -> Unit,
    onPair: () -> Unit,
    onSyncChange: (Boolean) -> Unit,
    onClipboardChange: (Boolean) -> Unit,
    onEditRoutes: () -> Unit,
    onUnpair: () -> Unit,
    onClear: () -> Unit,
) {
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("设置") },
                navigationIcon = { IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Outlined.ArrowBack, contentDescription = "返回") } },
            )
        },
    ) { padding ->
        Column(
            Modifier.fillMaxSize().padding(padding).verticalScroll(rememberScrollState()).padding(horizontal = 16.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            Section("同步") {
                SwitchRow("同步", "关掉后断开电脑，不收也不发", sync, enabled = peer != null, onChange = onSyncChange)
                HorizontalDivider()
                SwitchRow("收到时直接放进手机剪贴板", "默认关闭。打开后电脑复制的内容会覆盖手机剪贴板", toClipboard, onChange = onClipboardChange)
            }

            Section("配对的电脑") {
                if (peer == null) {
                    Text("还没有配对", style = MaterialTheme.typography.bodyMedium)
                    Button(onClick = onPair) { Text("输入邀请码") }
                } else {
                    InfoRow("电脑编号", peer.identity.id.take(8))
                    InfoRow("同步内容", modeLabel(peer.mode))
                    InfoRow("中转服务器", peer.relayHost?.let { "$it:${peer.relayPort}" } ?: "未设置")
                    InfoRow("直连地址", peer.directHost?.let { "$it:${peer.directPort}" } ?: "未设置")
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedButton(onClick = onEditRoutes) { Text("修改连接方式") }
                        TextButton(onClick = onUnpair) { Text("解除配对", color = MaterialTheme.colorScheme.error) }
                    }
                }
            }

            Section("这台手机") {
                InfoRow("设备编号", localId?.take(8) ?: "首次配对时生成")
                Text(
                    "密钥保存在 Android Keystore 里，无法导出，不会离开手机。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }

            Section("历史") {
                Text("手机上最多保留最近 200 条。", style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                OutlinedButton(onClick = onClear) { Text("清空历史") }
            }
            Text(
                "Daste 安卓版 $version · GPLv3",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(start = 4.dp, bottom = 24.dp),
            )
        }
    }

}

@Composable
fun RoutesDialog(peer: daste.android.Peer, onDismiss: () -> Unit, onSave: (daste.android.Peer) -> Unit) {
    var relayHost by remember { mutableStateOf(peer.relayHost.orEmpty()) }
    var relayPort by remember { mutableStateOf(peer.relayPort.takeIf { it > 0 }?.toString().orEmpty()) }
    var relayKey by remember { mutableStateOf(peer.relayKey.orEmpty()) }
    var directHost by remember { mutableStateOf(peer.directHost.orEmpty()) }
    var directPort by remember { mutableStateOf(peer.directPort.takeIf { it > 0 }?.toString().orEmpty()) }

    val relayEmpty = relayHost.isBlank() && relayPort.isBlank() && relayKey.isBlank()
    val relayOk = relayEmpty || Settings.validRelay(relayHost.trim().lowercase(), relayPort.toIntOrNull() ?: 0, relayKey.trim().lowercase())
    val directEmpty = directHost.isBlank() && directPort.isBlank()
    val directOk = directEmpty || Settings.validDirect(directHost.trim(), directPort.toIntOrNull() ?: 0)
    val any = !relayEmpty || !directEmpty

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("连接方式") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("手机先试中转，连不上再试直连。和电脑上的设置保持一致。", style = MaterialTheme.typography.bodySmall)
                OutlinedTextField(relayHost, { relayHost = it }, label = { Text("中转服务器地址") }, singleLine = true, modifier = Modifier.fillMaxWidth())
                OutlinedTextField(relayPort, { relayPort = it.filter(Char::isDigit).take(5) }, label = { Text("中转端口") }, singleLine = true,
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number), modifier = Modifier.fillMaxWidth())
                OutlinedTextField(relayKey, { relayKey = it }, label = { Text("中转访问密钥（64 位）") }, singleLine = true,
                    visualTransformation = PasswordVisualTransformation(), textStyle = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace),
                    modifier = Modifier.fillMaxWidth())
                if (!relayOk) Text("中转设置不完整或格式不对", color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
                Spacer(Modifier.height(4.dp))
                OutlinedTextField(directHost, { directHost = it }, label = { Text("电脑直连 IP（Tailscale 或局域网）") }, singleLine = true, modifier = Modifier.fillMaxWidth())
                OutlinedTextField(directPort, { directPort = it.filter(Char::isDigit).take(5) }, label = { Text("同步端口") }, singleLine = true,
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number), modifier = Modifier.fillMaxWidth())
                if (!directOk) Text("直连只支持 Tailscale（100.x）或局域网 IP", color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
            }
        },
        confirmButton = {
            TextButton(enabled = relayOk && directOk && any, onClick = {
                onSave(peer.copy(
                    relayHost = if (relayEmpty) null else relayHost.trim().lowercase(),
                    relayPort = if (relayEmpty) 0 else relayPort.toInt(),
                    relayKey = if (relayEmpty) null else relayKey.trim().lowercase(),
                    directHost = if (directEmpty) null else directHost.trim(),
                    directPort = if (directEmpty) 0 else directPort.toInt(),
                ))
            }) { Text("保存") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

@Composable
private fun Section(title: String, content: @Composable () -> Unit) {
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerLow)) {
        Column(Modifier.fillMaxWidth().padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(title, style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.primary)
            content()
        }
    }
}

@Composable
private fun SwitchRow(title: String, detail: String, checked: Boolean, enabled: Boolean = true, onChange: (Boolean) -> Unit) {
    Row(
        Modifier.fillMaxWidth().clickable(enabled = enabled) { onChange(!checked) },
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.bodyLarge)
            Text(detail, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        Spacer(Modifier.width(12.dp))
        Switch(checked = checked, onCheckedChange = onChange, enabled = enabled)
    }
}

@Composable
private fun InfoRow(label: String, value: String) {
    Row {
        Text(label, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.width(92.dp).alignByBaseline())
        Text(value, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f).alignByBaseline())
    }
}

private fun versionName(context: android.content.Context): String =
    runCatching { context.packageManager.getPackageInfo(context.packageName, 0).versionName }.getOrNull() ?: ""
