package daste.sync

import java.io.ByteArrayOutputStream

/** DK/Sync/TextWire.h: TextV1 (version 1) and PayloadV2 (version 2) messages. */
object Wire {
    const val HEADER = 12
    const val MAX_TEXT = 1024 * 1024
    const val MAX_META = 3 * 129 + 8
    const val MAX_PAYLOAD = Clip.PAYLOAD_LIMIT - 4096

    enum class Protocol(val version: Int, val create: Int, val ack: Int) {
        TEXT_V1(1, 4, 12),
        PAYLOAD_V2(2, 5, 13);

        val dataLimit: Int get() = if (this == PAYLOAD_V2) MAX_PAYLOAD else MAX_TEXT
    }

    enum class AckStage(val code: Int) { QUARANTINED(1), APPLIED(2) }

    class Message(
        val create: Boolean,
        val event: String,
        val origin: String,
        val objectId: String,
        val seq: Long,
        val data: ByteArray = ByteArray(0),
        val stage: AckStage = AckStage.QUARANTINED,
    ) {
        fun sameEvent(other: Message): Boolean =
            event == other.event && origin == other.origin && objectId == other.objectId && seq == other.seq

        fun ack(stage: AckStage) = Message(false, event, origin, objectId, seq, ByteArray(0), stage)
    }

    fun validData(data: ByteArray, protocol: Protocol): Boolean =
        if (protocol == Protocol.PAYLOAD_V2) data.size <= MAX_PAYLOAD && Clip.decode(data)?.let { !it.contains(Clip.Format.FILE_DROP) } == true
        else validText(data)

    fun encode(m: Message, protocol: Protocol): ByteArray? {
        if (!validWireId(m.event) || !validWireId(m.origin) || !validWireId(m.objectId) || m.seq <= 0) return null
        val meta = ByteArrayOutputStream()
        for (s in listOf(m.event, m.origin, m.objectId)) {
            meta.write(s.length)
            meta.write(s.toByteArray(Charsets.US_ASCII))
        }
        putBE(meta, m.seq, 8)
        if (m.create) {
            if (!validData(m.data, protocol)) return null
        } else {
            if (m.data.isNotEmpty()) return null
            meta.write(m.stage.code)
        }
        val metaBytes = meta.toByteArray()
        val out = ByteArrayOutputStream(HEADER + metaBytes.size + m.data.size)
        putBE(out, (metaBytes.size + m.data.size).toLong(), 4)
        putBE(out, protocol.version.toLong(), 2)
        putBE(out, (if (m.create) protocol.create else protocol.ack).toLong(), 2)
        putBE(out, metaBytes.size.toLong(), 4)
        out.write(metaBytes)
        out.write(m.data)
        return out.toByteArray()
    }

    /** Version field of an encoded message, or -1. */
    fun versionOf(b: ByteArray): Int = if (b.size >= HEADER) getBE(b, 4, 2).toInt() else -1

    fun decode(b: ByteArray, protocol: Protocol): Message? {
        if (b.size < HEADER || getBE(b, 4, 2).toInt() != protocol.version) return null
        val body = getBE(b, 0, 4)
        val kind = getBE(b, 6, 2).toInt()
        val metaSize = getBE(b, 8, 4)
        if (metaSize < 14 || metaSize > MAX_META + 1 || body < metaSize || body - metaSize > protocol.dataLimit) return null
        val create = when (kind) {
            protocol.create -> { if (metaSize > MAX_META || body - metaSize < (if (protocol == Protocol.PAYLOAD_V2) 19 else 4)) return null; true }
            protocol.ack -> { if (body != metaSize) return null; false }
            else -> return null
        }
        if (b.size.toLong() - HEADER != body) return null
        val meta = b.copyOfRange(HEADER, HEADER + metaSize.toInt())
        val data = b.copyOfRange(HEADER + metaSize.toInt(), b.size)
        var p = 0
        val ids = Array(3) { "" }
        for (i in 0 until 3) {
            if (p >= meta.size) return null
            val n = meta[p++].toInt() and 0xff
            if (n > meta.size - p) return null
            val s = String(meta, p, n, Charsets.ISO_8859_1)
            if (!validWireId(s)) return null
            ids[i] = s
            p += n
        }
        if (meta.size - p < 8) return null
        val seq = getBE(meta, p, 8)
        p += 8
        if (seq <= 0) return null
        return if (create) {
            if (p != meta.size || !validData(data, protocol)) null
            else Message(true, ids[0], ids[1], ids[2], seq, data)
        } else {
            if (meta.size - p != 1) return null
            val stage = when (meta[p].toInt()) { 1 -> AckStage.QUARANTINED; 2 -> AckStage.APPLIED; else -> return null }
            Message(false, ids[0], ids[1], ids[2], seq, ByteArray(0), stage)
        }
    }

    /** Strict UTF-16LE with a single terminating NUL (DK/Core/TextModel.h). */
    fun validText(b: ByteArray): Boolean {
        if (b.size < 4 || b.size > MAX_TEXT || b.size % 2 != 0 || b[b.size - 1].toInt() != 0 || b[b.size - 2].toInt() != 0) return false
        var i = 0
        while (i + 2 < b.size) {
            val u = (b[i].toInt() and 0xff) or ((b[i + 1].toInt() and 0xff) shl 8)
            if (u == 0) return false
            if (u in 0xd800..0xdbff) {
                if (i + 4 >= b.size) return false
                val v = (b[i + 2].toInt() and 0xff) or ((b[i + 3].toInt() and 0xff) shl 8)
                if (v !in 0xdc00..0xdfff) return false
                i += 2
            } else if (u in 0xdc00..0xdfff) return false
            i += 2
        }
        return true
    }

    /** Windows text uses CRLF; Android keeps it as is so round trips are exact. */
    fun textBytes(text: String): ByteArray? {
        if (text.isEmpty() || text.indexOf('\u0000') >= 0) return null
        val raw = text.toByteArray(Charsets.UTF_16LE)
        val out = raw.copyOf(raw.size + 2)
        return if (validText(out)) out else null
    }

    fun textOf(bytes: ByteArray): String? =
        if (validText(bytes)) String(bytes, 0, bytes.size - 2, Charsets.UTF_16LE) else null
}
