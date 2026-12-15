package daste.android

import android.content.ClipboardManager
import android.content.Context
import android.net.Uri
import android.widget.Toast
import java.util.concurrent.Executors

/** Turns clipboard or shared content into queued clips, off the main thread. */
object Sender {
    private val io = Executors.newSingleThreadExecutor()

    fun sendText(context: Context, text: String, done: (() -> Unit)? = null) =
        queue(context, done) { app -> app.store.enqueueText(text) }

    fun sendImage(context: Context, uri: Uri, done: (() -> Unit)? = null) =
        queue(context, done) { app ->
            val png = Images.pngFrom(app.contentResolver, uri)
            if (png == null) EnqueueResult.TOO_LARGE else app.store.enqueuePng(png, app.settings.peer()?.mode?.images == true)
        }

    /** Must run while this app has focus: Android only lets the focused app read the clipboard. */
    fun sendClipboard(context: Context, done: (() -> Unit)? = null) {
        val app = context.applicationContext as DasteApp
        val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        val clip = cm.primaryClip?.takeIf { it.itemCount > 0 }
        if (clip == null) { report(context, EnqueueResult.EMPTY); done?.invoke(); return }
        val item = clip.getItemAt(0)
        val uri = item.uri
        if (uri != null && clip.description.getMimeType(0)?.startsWith("image/") == true) {
            if (app.isOwnUri(uri)) { report(context, EnqueueResult.SAME_AS_RECEIVED); done?.invoke(); return }
            sendImage(context, uri, done)
            return
        }
        val text = item.coerceToText(context)?.toString().orEmpty()
        sendText(context, text, done)
    }

    private fun queue(context: Context, done: (() -> Unit)?, work: (DasteApp) -> EnqueueResult) {
        val app = context.applicationContext as DasteApp
        if (app.settings.peer() == null) { report(context, EnqueueResult.NOT_PAIRED); done?.invoke(); return }
        val main = android.os.Handler(context.mainLooper)
        io.execute {
            val result = try {
                if (app.store.localId.isEmpty()) app.store.localId = app.identity.load().first.id
                work(app)
            } catch (e: Exception) { EnqueueResult.TOO_LARGE }
            main.post {
                report(context, result)
                if (result == EnqueueResult.QUEUED) SyncService.start(context)
                done?.invoke()
            }
        }
    }

    fun message(context: Context, r: EnqueueResult): String = context.getString(when (r) {
        EnqueueResult.QUEUED -> if ((context.applicationContext as DasteApp).status.value.phase == Phase.ONLINE) R.string.sent_now else R.string.sent_queued
        EnqueueResult.EMPTY -> R.string.send_empty
        EnqueueResult.TOO_LARGE -> R.string.send_too_large
        EnqueueResult.INVITATION -> R.string.send_invitation
        EnqueueResult.NOT_PAIRED -> R.string.send_not_paired
        EnqueueResult.IMAGES_OFF -> R.string.send_images_off
        EnqueueResult.SAME_AS_RECEIVED -> R.string.send_same
    })

    private fun report(context: Context, r: EnqueueResult) =
        Toast.makeText(context.applicationContext, message(context, r), Toast.LENGTH_SHORT).show()
}
