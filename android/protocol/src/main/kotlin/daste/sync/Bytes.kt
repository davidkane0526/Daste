package daste.sync

import java.security.MessageDigest
import java.security.SecureRandom
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec

internal val secureRandom = SecureRandom()

fun ByteArray.toHex(): String {
    val digits = "0123456789abcdef"
    val out = CharArray(size * 2)
    for (i in indices) {
        val v = this[i].toInt() and 0xff
        out[i * 2] = digits[v ushr 4]
        out[i * 2 + 1] = digits[v and 15]
    }
    return String(out)
}

fun sha256Hex(data: ByteArray): String = MessageDigest.getInstance("SHA-256").digest(data).toHex()

fun sha256Hex(text: String): String = sha256Hex(text.toByteArray(Charsets.US_ASCII))

/** HMAC-SHA256 keyed by the ASCII bytes of [key], as the Windows client does. */
fun hmacSha256Hex(key: String, data: String): String {
    val mac = Mac.getInstance("HmacSHA256")
    mac.init(SecretKeySpec(key.toByteArray(Charsets.US_ASCII), "HmacSHA256"))
    return mac.doFinal(data.toByteArray(Charsets.US_ASCII)).toHex()
}

internal fun putBE(out: java.io.ByteArrayOutputStream, value: Long, count: Int) {
    for (i in count - 1 downTo 0) out.write(((value ushr (i * 8)) and 0xff).toInt())
}

internal fun getBE(b: ByteArray, position: Int, count: Int): Long {
    var n = 0L
    for (i in 0 until count) n = (n shl 8) or (b[position + i].toLong() and 0xff)
    return n
}

/** Constant-time comparison for equal-length ASCII secrets. */
internal fun secretEquals(a: String, b: String): Boolean {
    if (a.length != b.length) return false
    var diff = 0
    for (i in a.indices) diff = diff or (a[i].code xor b[i].code)
    return diff == 0
}
