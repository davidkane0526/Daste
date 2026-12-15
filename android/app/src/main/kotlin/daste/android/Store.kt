package daste.android

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import daste.sync.Clip
import daste.sync.Outgoing
import daste.sync.Privacy
import daste.sync.ReceiveResult
import daste.sync.SyncStore
import daste.sync.Wire
import daste.sync.newWireId
import daste.sync.sha256Hex
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileOutputStream

/** One row of the history shown in the app. */
data class ClipRow(
    val id: Long,
    val incoming: Boolean,
    val text: String?,
    val image: File?,
    val created: Long,
    /** Outgoing only: still waiting for the PC to confirm. */
    val pending: Boolean,
    /** Outgoing only: the PC could not take it (too big, or images are off). */
    val skipped: Boolean,
)

enum class EnqueueResult { QUEUED, EMPTY, TOO_LARGE, INVITATION, NOT_PAIRED, IMAGES_OFF, SAME_AS_RECEIVED }

/**
 * History, outbox and receipt journal in one SQLite file. Every write that the
 * sync session relies on (claim backoff, finish, receive) commits before it
 * returns, so an ACK is only sent for data that is already on disk.
 */
class Store(private val context: Context, private val onReceived: (ClipRow) -> Unit) : SyncStore {
    private val db = Helper(context).writableDatabase
    private val imageDir = File(context.filesDir, "images").apply { mkdirs() }

    private val _version = MutableStateFlow(0L)
    /** Bumps on every change so the UI can reload. */
    val version: StateFlow<Long> = _version

    @Volatile var localId: String = ""

    private fun changed() { _version.value = _version.value + 1 }

    // ---- local clips ----

    fun enqueueText(raw: String): EnqueueResult {
        if (raw.isEmpty() || raw.isBlank()) return EnqueueResult.EMPTY
        // Windows text uses CRLF line endings.
        val text = raw.replace("\r\n", "\n").replace('\r', '\n').replace("\n", "\r\n")
        val bytes = Wire.textBytes(text) ?: return EnqueueResult.EMPTY
        if (Privacy.containsInvitation(bytes)) return EnqueueResult.INVITATION
        if (bytes.size > Clip.AUTO_TEXT_LIMIT) return EnqueueResult.TOO_LARGE
        if (text == latestIncomingText()) return EnqueueResult.SAME_AS_RECEIVED
        return enqueue(text, null, bytes)
    }

    /** [png] must already be a PNG within the automatic image limit. */
    fun enqueuePng(png: ByteArray, imagesAllowed: Boolean): EnqueueResult {
        if (!imagesAllowed) return EnqueueResult.IMAGES_OFF
        if (!Clip.looksLikePng(png) || png.size > Clip.AUTO_IMAGE_LIMIT) return EnqueueResult.TOO_LARGE
        val file = writeImage(png)
        return enqueue(null, file, null)
    }

    private fun enqueue(text: String?, image: File?, textBytes: ByteArray?): EnqueueResult {
        if (localId.isEmpty()) return EnqueueResult.NOT_PAIRED
        db.beginTransaction()
        try {
            val seq = nextSeq()
            val now = System.currentTimeMillis()
            val event = newWireId()
            val clipId = db.insertOrThrow("clips", null, ContentValues().apply {
                put("incoming", 0); put("text", text); put("image", image?.name); put("created", now)
                put("event", event); put("state", STATE_PENDING)
            })
            db.insertOrThrow("outbox", null, ContentValues().apply {
                put("clip_id", clipId); put("event", event); put("origin", localId); put("object", newWireId())
                put("seq", seq); put("text", textBytes); put("image", image?.name); put("next_attempt", 0L); put("attempts", 0)
            })
            db.setTransactionSuccessful()
        } finally { db.endTransaction() }
        prune()
        changed()
        return EnqueueResult.QUEUED
    }

    private fun nextSeq(): Long {
        val c = db.rawQuery("SELECT value FROM meta WHERE key='seq'", null)
        val current = c.use { if (it.moveToFirst()) it.getLong(0) else 0L }
        val next = current + 1
        db.execSQL("INSERT OR REPLACE INTO meta(key, value) VALUES('seq', ?)", arrayOf<Any>(next))
        return next
    }

    private fun latestIncomingText(): String? =
        db.rawQuery("SELECT text FROM clips WHERE incoming=1 ORDER BY id DESC LIMIT 1", null).use {
            if (it.moveToFirst() && !it.isNull(0)) it.getString(0) else null
        }

    // ---- SyncStore ----

    override fun claim(nowMillis: Long): Outgoing? {
        db.beginTransaction()
        try {
            val c = db.rawQuery(
                "SELECT id, event, origin, object, seq, text, image, attempts FROM outbox WHERE next_attempt <= ? AND origin = ? ORDER BY next_attempt, id LIMIT 1",
                arrayOf(nowMillis.toString(), localId)
            )
            val item = c.use {
                if (!it.moveToFirst()) return@use null
                val id = it.getLong(0)
                val attempts = it.getInt(7)
                val payload = if (it.isNull(6)) null else readImage(it.getString(6))?.let { png -> Clip.encode(Clip.png(png)) }
                val text = if (it.isNull(5)) null else it.getBlob(5)
                // Retry later if this attempt does not end in an Applied ACK; newer items are not blocked.
                val delay = minOf(60_000L, 2_000L shl minOf(attempts, 5))
                db.execSQL("UPDATE outbox SET next_attempt=?, attempts=? WHERE id=?", arrayOf<Any>(nowMillis + delay, attempts + 1, id))
                Outgoing(it.getString(1), it.getString(2), it.getString(3), it.getLong(4), text, payload ?: if (text == null) ByteArray(0) else null)
            }
            db.setTransactionSuccessful()
            return item
        } finally { db.endTransaction() }
    }

    override fun finish(item: Outgoing) = complete(item, STATE_DELIVERED)

    override fun skip(item: Outgoing) = complete(item, STATE_SKIPPED)

    private fun complete(item: Outgoing, state: Int) {
        db.beginTransaction()
        try {
            db.delete("outbox", "event=?", arrayOf(item.event))
            db.execSQL("UPDATE clips SET state=? WHERE event=? AND incoming=0", arrayOf<Any>(state, item.event))
            db.setTransactionSuccessful()
        } finally { db.endTransaction() }
        changed()
    }

    override fun receive(message: Wire.Message, protocol: Wire.Protocol, payload: Clip.Payload?): ReceiveResult {
        val hash = sha256Hex(message.data)
        // A replay of what we already stored is acknowledged as applied again.
        db.rawQuery("SELECT origin, object, seq, hash FROM receipts WHERE event=?", arrayOf(message.event)).use {
            if (it.moveToFirst()) {
                val same = it.getString(0) == message.origin && it.getString(1) == message.objectId && it.getLong(2) == message.seq && it.getString(3) == hash
                return if (same) ReceiveResult.REPLAY else ReceiveResult.QUARANTINED
            }
        }
        val clash = db.rawQuery(
            "SELECT 1 FROM receipts WHERE object=? OR (origin=? AND seq=?) LIMIT 1",
            arrayOf(message.objectId, message.origin, message.seq.toString())
        ).use { it.moveToFirst() }
        if (clash) return ReceiveResult.QUARANTINED

        var text: String? = null
        var image: File? = null
        if (payload == null) {
            text = Wire.textOf(message.data) ?: return ReceiveResult.REJECTED
        } else if (Clip.autoImage(payload)) {
            val png = payload.find(Clip.Format.PNG)?.bytes ?: payload.find(Clip.Format.DIB)?.bytes?.let { dibToPng(it) }
            if (png == null || !Clip.looksLikePng(png)) return ReceiveResult.QUARANTINED
            image = writeImage(png)
        } else {
            // LIVE/4 rich text: keep the plain Unicode text, which is what a phone can paste.
            val unicode = payload.find(Clip.Format.UNICODE_TEXT)?.bytes ?: return ReceiveResult.REJECTED
            text = Wire.textOf(unicode) ?: return ReceiveResult.REJECTED
        }

        val now = System.currentTimeMillis()
        db.beginTransaction()
        val rowId = try {
            db.insertOrThrow("receipts", null, ContentValues().apply {
                put("event", message.event); put("origin", message.origin); put("object", message.objectId)
                put("seq", message.seq); put("hash", hash); put("received", now)
            })
            val id = db.insertOrThrow("clips", null, ContentValues().apply {
                put("incoming", 1); put("text", text); put("image", image?.name); put("created", now)
                put("event", message.event); put("state", STATE_DELIVERED)
            })
            db.setTransactionSuccessful()
            id
        } catch (e: Exception) {
            null
        } finally { db.endTransaction() }
        if (rowId == null) { image?.delete(); return ReceiveResult.QUARANTINED }
        prune()
        changed()
        onReceived(ClipRow(rowId, true, text, image, now, pending = false, skipped = false))
        return ReceiveResult.APPLIED
    }

    // ---- history ----

    fun history(limit: Int = HISTORY_LIMIT): List<ClipRow> =
        db.rawQuery("SELECT id, incoming, text, image, created, state FROM clips ORDER BY id DESC LIMIT ?", arrayOf(limit.toString())).use { c ->
            buildList {
                while (c.moveToNext()) {
                    val state = c.getInt(5)
                    add(ClipRow(
                        id = c.getLong(0), incoming = c.getInt(1) == 1,
                        text = if (c.isNull(2)) null else c.getString(2),
                        image = if (c.isNull(3)) null else File(imageDir, c.getString(3)),
                        created = c.getLong(4),
                        pending = c.getInt(1) == 0 && state == STATE_PENDING,
                        skipped = c.getInt(1) == 0 && state == STATE_SKIPPED,
                    ))
                }
            }
        }

    fun pendingCount(): Int = db.rawQuery("SELECT COUNT(*) FROM outbox", null).use { if (it.moveToFirst()) it.getInt(0) else 0 }

    fun delete(id: Long) {
        db.beginTransaction()
        try {
            val event = db.rawQuery("SELECT event FROM clips WHERE id=?", arrayOf(id.toString())).use { if (it.moveToFirst()) it.getString(0) else null }
            db.delete("clips", "id=?", arrayOf(id.toString()))
            // Deleting an unsent clip also stops it from being sent.
            if (event != null) db.delete("outbox", "event=?", arrayOf(event))
            db.setTransactionSuccessful()
        } finally { db.endTransaction() }
        cleanImages()
        changed()
    }

    fun clearHistory() {
        db.beginTransaction()
        try {
            db.delete("clips", "event NOT IN (SELECT event FROM outbox)", null)
            db.setTransactionSuccessful()
        } finally { db.endTransaction() }
        cleanImages()
        changed()
    }

    /** Called when the PC is unpaired: nothing queued for it may go to another device. */
    fun dropOutbox() {
        db.beginTransaction()
        try {
            db.execSQL("UPDATE clips SET state=? WHERE incoming=0 AND state=?", arrayOf<Any>(STATE_SKIPPED, STATE_PENDING))
            db.delete("outbox", null, null)
            db.setTransactionSuccessful()
        } finally { db.endTransaction() }
        cleanImages()
        changed()
    }

    private fun prune() {
        db.execSQL("DELETE FROM clips WHERE id NOT IN (SELECT id FROM clips ORDER BY id DESC LIMIT $HISTORY_LIMIT) AND event NOT IN (SELECT event FROM outbox)")
        db.execSQL("DELETE FROM receipts WHERE event NOT IN (SELECT event FROM receipts ORDER BY received DESC LIMIT $RECEIPT_LIMIT)")
        cleanImages()
    }

    private fun cleanImages() {
        val used = HashSet<String>()
        db.rawQuery("SELECT image FROM clips WHERE image IS NOT NULL UNION SELECT image FROM outbox WHERE image IS NOT NULL", null).use {
            while (it.moveToNext()) used += it.getString(0)
        }
        imageDir.listFiles()?.forEach { if (it.name !in used && it.name.endsWith(".png")) it.delete() }
    }

    private fun writeImage(png: ByteArray): File {
        val file = File(imageDir, "${newWireId()}.png")
        FileOutputStream(file).use { out -> out.write(png); out.fd.sync() }
        return file
    }

    private fun readImage(name: String): ByteArray? = File(imageDir, name).takeIf { it.isFile }?.readBytes()

    private fun dibToPng(dib: ByteArray): ByteArray? {
        val bmp = Clip.dibToBmp(dib) ?: return null
        val bitmap = BitmapFactory.decodeByteArray(bmp, 0, bmp.size) ?: return null
        return ByteArrayOutputStream().use { out ->
            bitmap.compress(Bitmap.CompressFormat.PNG, 100, out); bitmap.recycle(); out.toByteArray()
        }
    }

    private class Helper(context: Context) : SQLiteOpenHelper(context, "daste.db", null, 1) {
        override fun onCreate(db: SQLiteDatabase) {
            db.execSQL("CREATE TABLE clips(id INTEGER PRIMARY KEY AUTOINCREMENT, incoming INTEGER NOT NULL, text TEXT, image TEXT, created INTEGER NOT NULL, event TEXT NOT NULL, state INTEGER NOT NULL)")
            db.execSQL("CREATE INDEX clips_event ON clips(event)")
            db.execSQL("CREATE TABLE outbox(id INTEGER PRIMARY KEY AUTOINCREMENT, clip_id INTEGER NOT NULL, event TEXT NOT NULL UNIQUE, origin TEXT NOT NULL, object TEXT NOT NULL UNIQUE, seq INTEGER NOT NULL, text BLOB, image TEXT, next_attempt INTEGER NOT NULL, attempts INTEGER NOT NULL, UNIQUE(origin, seq))")
            db.execSQL("CREATE TABLE receipts(event TEXT PRIMARY KEY, origin TEXT NOT NULL, object TEXT NOT NULL UNIQUE, seq INTEGER NOT NULL, hash TEXT NOT NULL, received INTEGER NOT NULL, UNIQUE(origin, seq))")
            db.execSQL("CREATE TABLE meta(key TEXT PRIMARY KEY, value INTEGER NOT NULL)")
        }
        override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {}
    }

    companion object {
        const val HISTORY_LIMIT = 200
        const val RECEIPT_LIMIT = 5000
        private const val STATE_PENDING = 0
        private const val STATE_DELIVERED = 1
        private const val STATE_SKIPPED = 2
    }
}
