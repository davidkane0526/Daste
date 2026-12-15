package daste.sync

import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.Socket
import java.net.SocketTimeoutException

class ProtocolException(message: String) : IOException(message)

/**
 * Bounded reads and writes on an authenticated stream with an absolute
 * deadline. Every [send] call becomes its own TLS record write, because the
 * Windows peer reads exactly one logical message per record.
 */
class Channel(val socket: Socket, private val clock: () -> Long = System::nanoTime) {
    private val input: InputStream = socket.getInputStream()
    private val output: OutputStream = socket.getOutputStream()

    class Deadline(val atNanos: Long)

    fun deadlineIn(millis: Long) = Deadline(clock() + millis * 1_000_000L)

    @Volatile var closed = false
        private set

    private fun arm(end: Deadline) {
        val left = (end.atNanos - clock()) / 1_000_000L
        if (left <= 0) throw SocketTimeoutException("deadline")
        socket.soTimeout = left.coerceAtMost(Int.MAX_VALUE.toLong()).toInt().coerceAtLeast(1)
    }

    fun send(bytes: ByteArray, end: Deadline) {
        if (closed) throw IOException("closed")
        arm(end)
        output.write(bytes)
        output.flush()
    }

    fun readExact(n: Int, end: Deadline): ByteArray {
        val out = ByteArray(n)
        var got = 0
        while (got < n) {
            arm(end)
            val r = input.read(out, got, n - got)
            if (r < 0) throw IOException("peer closed")
            got += r
        }
        return out
    }

    fun close() {
        closed = true
        try { socket.close() } catch (_: IOException) {}
    }
}

/** LiveFramePort: 4-byte big-endian length, then the body (≤1 MiB writes). */
object LiveFrame {
    fun limit(images: Boolean): Int =
        (if (images) Clip.AUTO_IMAGE_LIMIT + 64 else 65536) + Wire.HEADER + Wire.MAX_META + 1

    fun send(channel: Channel, bytes: ByteArray, limit: Int, end: Channel.Deadline) {
        if (bytes.size > limit) throw ProtocolException("frame too large")
        val len = byteArrayOf((bytes.size ushr 24).toByte(), (bytes.size ushr 16).toByte(), (bytes.size ushr 8).toByte(), bytes.size.toByte())
        channel.send(len, end)
        var p = 0
        while (p < bytes.size) {
            val n = minOf(bytes.size - p, 1024 * 1024)
            channel.send(bytes.copyOfRange(p, p + n), end)
            p += n
        }
    }

    fun receive(channel: Channel, limit: Int, end: Channel.Deadline): ByteArray {
        val n = getBE(channel.readExact(4, end), 0, 4)
        if (n > limit) throw ProtocolException("frame too large")
        return if (n == 0L) ByteArray(0) else channel.readExact(n.toInt(), end)
    }
}

/** Enrollment messages: 2-byte big-endian length then ASCII, one record each. */
object InviteFrame {
    fun send(channel: Channel, message: String, end: Channel.Deadline) {
        val body = message.toByteArray(Charsets.US_ASCII)
        if (body.isEmpty() || body.size > 512) throw ProtocolException("invite message size")
        channel.send(byteArrayOf((body.size ushr 8).toByte(), body.size.toByte()) + body, end)
    }

    fun receive(channel: Channel, end: Channel.Deadline): String {
        val n = getBE(channel.readExact(2, end), 0, 2).toInt()
        if (n == 0 || n > 512) throw ProtocolException("invite message size")
        return String(channel.readExact(n, end), Charsets.US_ASCII)
    }
}
