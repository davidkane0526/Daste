package daste.android.ui

import android.content.Intent
import android.graphics.BitmapFactory
import android.text.format.DateUtils
import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.ContentCopy
import androidx.compose.material.icons.outlined.ContentPaste
import androidx.compose.material.icons.outlined.Delete
import androidx.compose.material.icons.outlined.Image
import androidx.compose.material.icons.outlined.Laptop
import androidx.compose.material.icons.outlined.PhoneAndroid
import androidx.compose.material.icons.outlined.Settings
import androidx.compose.material.icons.outlined.Share
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import daste.android.ClipRow
import daste.android.DasteApp
import daste.android.Phase
import daste.android.Sender
import daste.android.SyncService
import daste.android.SyncStatus
import daste.sync.LiveMode
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

@Composable
fun HomeScreen(onPair: () -> Unit, onSettings: () -> Unit) {
    val context = LocalContext.current
    val app = context.applicationContext as DasteApp
    val status by app.status.collectAsState()
    val version by app.store.version.collectAsState()
    val peer = remember(status.phase, version) { app.settings.peer() }
    val history by produceState(emptyList<ClipRow>(), version) { value = withContext(Dispatchers.IO) { app.store.history() } }
    val pickImage = rememberLauncherForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri != null) Sender.sendImage(context, uri)
    }
    HomeContent(
        status = status,
        mode = peer?.mode,
        history = history,
        onPair = onPair,
        onSettings = onSettings,
        onSendClipboard = { Sender.sendClipboard(context) },
        onPickImage = { pickImage.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) },
        onCopy = { row ->
            // Android 13+ shows its own "copied" notice.
            if (app.copyToClipboard(row) && android.os.Build.VERSION.SDK_INT < 33) Toast.makeText(context, "已复制", Toast.LENGTH_SHORT).show()
        },
        onShare = { row ->
            val send = Intent(Intent.ACTION_SEND)
            if (row.text != null) send.setType("text/plain").putExtra(Intent.EXTRA_TEXT, row.text.replace("\r\n", "\n"))
            else if (row.image != null) send.setType("image/png").putExtra(Intent.EXTRA_STREAM, app.imageUri(row.image)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            context.startActivity(Intent.createChooser(send, null))
        },
        onDelete = { row -> app.store.delete(row.id) },
    )
}

/** Stateless home screen; [mode] is null while no PC is paired. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HomeContent(
    status: SyncStatus,
    mode: LiveMode?,
    history: List<ClipRow>,
    onPair: () -> Unit,
    onSettings: () -> Unit,
    onSendClipboard: () -> Unit,
    onPickImage: () -> Unit,
    onCopy: (ClipRow) -> Unit,
    onShare: (ClipRow) -> Unit,
    onDelete: (ClipRow) -> Unit,
) {
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Daste", fontWeight = FontWeight.SemiBold) },
                actions = { IconButton(onClick = onSettings) { Icon(Icons.Outlined.Settings, contentDescription = "设置") } },
            )
        },
    ) { padding ->
        LazyColumn(
            modifier = Modifier.fillMaxSize(),
            contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = padding.calculateTopPadding() + 4.dp, bottom = padding.calculateBottomPadding() + 24.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            if (mode == null) {
                item { PairPrompt(onPair) }
            } else {
                item { StatusCard(status) }
                item {
                    Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                        Button(onClick = onSendClipboard, modifier = Modifier.weight(1f).height(52.dp)) {
                            Icon(Icons.Outlined.ContentPaste, contentDescription = null, modifier = Modifier.size(20.dp))
                            Spacer(Modifier.width(8.dp))
                            Text("发送剪贴板", maxLines = 1)
                        }
                        if (mode.images) {
                            FilledTonalButton(onClick = onPickImage, modifier = Modifier.height(52.dp)) {
                                Icon(Icons.Outlined.Image, contentDescription = null, modifier = Modifier.size(20.dp))
                                Spacer(Modifier.width(8.dp))
                                Text("发图片", maxLines = 1)
                            }
                        }
                    }
                }
            }
            if (mode != null || history.isNotEmpty()) {
                item {
                    Text(
                        if (history.isEmpty()) "还没有记录" else "最近 ${history.size} 条",
                        style = MaterialTheme.typography.titleSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        modifier = Modifier.padding(top = 8.dp, start = 4.dp),
                    )
                }
            }
            if (history.isEmpty() && mode != null) {
                item {
                    Text(
                        "在电脑上复制文字或图片，会自动出现在这里，点一下就能复制到手机。",
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        modifier = Modifier.padding(horizontal = 4.dp),
                    )
                }
            }
            items(history, key = { it.id }) { row -> ClipCard(row, onCopy, onShare, onDelete) }
        }
    }
}

@Composable
private fun PairPrompt(onPair: () -> Unit) {
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer)) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("先配对你的电脑", style = MaterialTheme.typography.titleLarge, color = MaterialTheme.colorScheme.onPrimaryContainer)
            Text(
                "1. 在电脑的 Daste 里生成邀请码\n2. 把邀请码发到手机，复制下来\n3. 回到这里，点下面的按钮",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onPrimaryContainer,
            )
            Button(onClick = onPair, modifier = Modifier.fillMaxWidth().height(48.dp)) { Text("输入邀请码") }
        }
    }
}

@Composable
fun StatusCard(status: SyncStatus) {
    val context = LocalContext.current
    val dot = when (status.phase) {
        Phase.ONLINE -> StatusColors.online
        Phase.CONNECTING -> StatusColors.busy
        Phase.RETRYING -> StatusColors.problem
        else -> StatusColors.idle
    }
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
        Row(Modifier.padding(horizontal = 16.dp, vertical = 14.dp), verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(10.dp).clip(CircleShape).background(dot))
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(SyncService.statusTitle(context, status), style = MaterialTheme.typography.titleMedium)
                val detail = status.problem?.takeIf { status.phase != Phase.ONLINE }
                    ?: status.lastContact.takeIf { it > 0 }?.let { "上次联系 ${relativeTime(it)}" }
                if (detail != null) {
                    Text(detail, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ClipCard(row: ClipRow, onCopy: (ClipRow) -> Unit, onShare: (ClipRow) -> Unit, onDelete: (ClipRow) -> Unit) {
    var menu by remember { mutableStateOf(false) }
    Box {
        Card(
            modifier = Modifier.fillMaxWidth().combinedClickable(
                onClick = { onCopy(row) },
                onLongClick = { menu = true },
            ),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerLow),
        ) {
            Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                if (row.text != null) {
                    Text(
                        row.text.replace("\r\n", "\n").trim(),
                        style = MaterialTheme.typography.bodyLarge,
                        maxLines = 4,
                        overflow = TextOverflow.Ellipsis,
                    )
                } else if (row.image != null) {
                    Thumbnail(row.image)
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(
                        if (row.incoming) Icons.Outlined.Laptop else Icons.Outlined.PhoneAndroid,
                        contentDescription = null,
                        modifier = Modifier.size(14.dp),
                        tint = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    Spacer(Modifier.width(6.dp))
                    Text(
                        buildString {
                            append(if (row.incoming) "来自电脑" else "来自手机")
                            append(" · ")
                            append(relativeTime(row.created))
                        },
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        modifier = Modifier.weight(1f),
                    )
                    when {
                        row.pending -> Badge("等待发送", MaterialTheme.colorScheme.tertiary)
                        row.skipped -> Badge("电脑未接收", MaterialTheme.colorScheme.error)
                    }
                }
            }
        }
        DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
            DropdownMenuItem(text = { Text("复制") }, leadingIcon = { Icon(Icons.Outlined.ContentCopy, null) }, onClick = {
                menu = false; onCopy(row)
            })
            DropdownMenuItem(text = { Text("分享") }, leadingIcon = { Icon(Icons.Outlined.Share, null) }, onClick = {
                menu = false; onShare(row)
            })
            DropdownMenuItem(text = { Text(if (row.pending) "删除（不再发送）" else "删除") }, leadingIcon = { Icon(Icons.Outlined.Delete, null) }, onClick = {
                menu = false; onDelete(row)
            })
        }
    }
}

@Composable
private fun Badge(text: String, color: Color) {
    Text(
        text,
        style = MaterialTheme.typography.labelSmall,
        color = color,
        modifier = Modifier.clip(RoundedCornerShape(6.dp)).background(color.copy(alpha = 0.12f)).padding(horizontal = 6.dp, vertical = 2.dp),
    )
}

@Composable
private fun Thumbnail(file: File) {
    val bitmap by produceState<ImageBitmap?>(null, file) {
        value = withContext(Dispatchers.IO) {
            val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeFile(file.path, bounds)
            var sample = 1
            while (bounds.outWidth / sample > 1080 || bounds.outHeight / sample > 1080) sample *= 2
            BitmapFactory.decodeFile(file.path, BitmapFactory.Options().apply { inSampleSize = sample })?.asImageBitmap()
        }
    }
    val shape = RoundedCornerShape(8.dp)
    val b = bitmap
    if (b == null) {
        Box(Modifier.fillMaxWidth().height(120.dp).clip(shape).background(MaterialTheme.colorScheme.surfaceVariant))
    } else {
        // Wide shots keep their shape; tall ones are cropped to a tidy band.
        val ratio = (b.width.toFloat() / b.height.coerceAtLeast(1)).coerceIn(1.2f, 3f)
        Image(
            bitmap = b,
            contentDescription = "图片",
            contentScale = ContentScale.Crop,
            modifier = Modifier.fillMaxWidth().aspectRatio(ratio).clip(shape),
        )
    }
}

fun relativeTime(millis: Long): String {
    val now = System.currentTimeMillis()
    if (now - millis in 0 until DateUtils.MINUTE_IN_MILLIS) return "刚刚"
    return DateUtils.getRelativeTimeSpanString(millis, now, DateUtils.MINUTE_IN_MILLIS, DateUtils.FORMAT_ABBREV_RELATIVE).toString()
}
