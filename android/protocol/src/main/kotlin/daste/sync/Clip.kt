package daste.sync

import java.io.ByteArrayOutputStream

/** DCP1 clipboard envelope (DK/Sync/ClipPayload.h, DK/Core/ClipboardPayload.h). */
object Clip {
    const val PAYLOAD_LIMIT = 16 * 1024 * 1024
    const val FORMAT_LIMIT = 16
    const val AUTO_IMAGE_LIMIT = 8 * 1024 * 1024
    const val AUTO_TEXT_LIMIT = 65536

    enum class Format(val code: Int) { UNICODE_TEXT(1), ANSI_TEXT(2), RICH_TEXT(3), HTML(4), PNG(5), DIB(6), DIB_V5(7), FILE_DROP(8) }

    enum class Encoding(val code: Int) { UTF8(0), UTF16LE(1), LEGACY_CODE_PAGE(2), RTF(3), HTML_CLIPBOARD(4), PNG(5), DIB(6), DIB_V5(7), FILE_DROP(8) }

    class Item(val format: Format, val encoding: Encoding, val codePage: Long, val bytes: ByteArray)

    class Payload(val items: List<Item>) {
        fun contains(format: Format) = items.any { it.format == format }
        fun find(format: Format) = items.firstOrNull { it.format == format }
        val totalBytes: Long get() = items.sumOf { it.bytes.size.toLong() }
    }

    private fun compatible(f: Format, e: Encoding): Boolean = when (f) {
        Format.UNICODE_TEXT -> e == Encoding.UTF8 || e == Encoding.UTF16LE
        Format.ANSI_TEXT -> e == Encoding.UTF8 || e == Encoding.LEGACY_CODE_PAGE
        Format.RICH_TEXT -> e == Encoding.RTF
        Format.HTML -> e == Encoding.UTF8 || e == Encoding.HTML_CLIPBOARD
        Format.PNG -> e == Encoding.PNG
        Format.DIB -> e == Encoding.DIB
        Format.DIB_V5 -> e == Encoding.DIB_V5
        Format.FILE_DROP -> e == Encoding.FILE_DROP
    }

    fun valid(p: Payload): Boolean {
        if (p.items.isEmpty() || p.items.size > FORMAT_LIMIT || p.totalBytes > PAYLOAD_LIMIT) return false
        val seen = HashSet<Format>()
        for (item in p.items) {
            if (item.bytes.isEmpty() || !compatible(item.format, item.encoding)) return false
            if (item.encoding != Encoding.LEGACY_CODE_PAGE && item.codePage != 0L) return false
            if (item.codePage !in 0..0xffffffffL) return false
            if (!seen.add(item.format)) return false
        }
        return true
    }

    fun encode(p: Payload): ByteArray? {
        if (!valid(p)) return null
        val out = ByteArrayOutputStream()
        out.write(byteArrayOf('D'.code.toByte(), 'C'.code.toByte(), 'P'.code.toByte(), '1'.code.toByte()))
        putBE(out, p.items.size.toLong(), 4)
        for (item in p.items) {
            out.write(item.format.code)
            out.write(item.encoding.code)
            putBE(out, item.codePage, 4)
            putBE(out, item.bytes.size.toLong(), 4)
            out.write(item.bytes)
        }
        return out.toByteArray().takeIf { it.size <= PAYLOAD_LIMIT }
    }

    fun decode(data: ByteArray): Payload? {
        if (data.size < 8 || data.size > PAYLOAD_LIMIT) return null
        if (data[0] != 'D'.code.toByte() || data[1] != 'C'.code.toByte() || data[2] != 'P'.code.toByte() || data[3] != '1'.code.toByte()) return null
        val count = getBE(data, 4, 4)
        if (count < 1 || count > FORMAT_LIMIT) return null
        var p = 8
        val items = ArrayList<Item>()
        for (i in 0 until count.toInt()) {
            if (data.size - p < 10) return null
            val format = Format.entries.firstOrNull { it.code == (data[p].toInt() and 0xff) } ?: return null
            val encoding = Encoding.entries.firstOrNull { it.code == (data[p + 1].toInt() and 0xff) } ?: return null
            val codePage = getBE(data, p + 2, 4)
            val length = getBE(data, p + 6, 4)
            p += 10
            if (length == 0L || length > data.size - p) return null
            items += Item(format, encoding, codePage, data.copyOfRange(p, p + length.toInt()))
            p += length.toInt()
        }
        if (p != data.size) return null
        val payload = Payload(items)
        return if (valid(payload)) payload else null
    }

    fun png(bytes: ByteArray) = Payload(listOf(Item(Format.PNG, Encoding.PNG, 0, bytes)))

    /** A single PNG or DIB within the automatic image limit (AutoPayloadPolicy.h). */
    fun autoImage(p: Payload): Boolean =
        valid(p) && p.items.size == 1 && p.totalBytes <= AUTO_IMAGE_LIMIT && (p.contains(Format.DIB) || p.contains(Format.PNG))

    /** LIVE/4 passive rich text: Unicode plus optional ANSI, HTML or RTF companions. */
    fun autoRichText(p: Payload): Boolean {
        if (!valid(p) || p.items.size < 2) return false
        val text = p.find(Format.UNICODE_TEXT) ?: return false
        if (!p.contains(Format.HTML) && !p.contains(Format.RICH_TEXT)) return false
        if (text.encoding != Encoding.UTF16LE || text.bytes.size > AUTO_TEXT_LIMIT || !Wire.validText(text.bytes)) return false
        return p.items.all { it.format in setOf(Format.UNICODE_TEXT, Format.ANSI_TEXT, Format.HTML, Format.RICH_TEXT) }
    }

    private val PNG_SIGNATURE = byteArrayOf(0x89.toByte(), 'P'.code.toByte(), 'N'.code.toByte(), 'G'.code.toByte(), 13, 10, 26, 10)

    fun looksLikePng(b: ByteArray): Boolean = b.size > 8 && (0 until 8).all { b[it] == PNG_SIGNATURE[it] }

    /** Wraps a packed DIB in a BITMAPFILEHEADER so platform decoders can read it. */
    fun dibToBmp(dib: ByteArray): ByteArray? {
        if (dib.size < 40) return null
        fun le32(i: Int) = (dib[i].toLong() and 0xff) or ((dib[i + 1].toLong() and 0xff) shl 8) or ((dib[i + 2].toLong() and 0xff) shl 16) or ((dib[i + 3].toLong() and 0xff) shl 24)
        fun le16(i: Int) = (dib[i].toInt() and 0xff) or ((dib[i + 1].toInt() and 0xff) shl 8)
        val headerSize = le32(0)
        if (headerSize < 40 || headerSize > dib.size) return null
        val bitCount = le16(14)
        val compression = le32(16)
        var colors = le32(32)
        if (colors == 0L && bitCount <= 8) colors = 1L shl bitCount
        val masks = if (headerSize == 40L && compression == 3L) 12 else if (headerSize == 40L && compression == 6L) 16 else 0
        val offset = 14L + headerSize + masks + colors * 4
        if (offset > 14L + dib.size) return null
        val total = 14 + dib.size
        val out = ByteArray(total)
        out[0] = 'B'.code.toByte(); out[1] = 'M'.code.toByte()
        for (i in 0 until 4) out[2 + i] = (total ushr (8 * i)).toByte()
        for (i in 0 until 4) out[10 + i] = (offset ushr (8 * i)).toByte()
        System.arraycopy(dib, 0, out, 14, dib.size)
        return out
    }
}
