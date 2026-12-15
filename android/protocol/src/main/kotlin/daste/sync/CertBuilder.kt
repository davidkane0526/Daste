package daste.sync

import java.io.ByteArrayOutputStream
import java.math.BigInteger
import java.security.PublicKey
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.TimeZone

/**
 * Minimal DER writer for a self-signed RSA device certificate with the same
 * profile as the Windows client (WindowsLocalCertificateStore.h):
 * SHA256withRSA, key usage digitalSignature|keyEncipherment (critical) and
 * extended key usage serverAuth + clientAuth. The signer may be a hardware
 * key that never leaves the Android Keystore.
 */
object CertBuilder {
    private fun tlv(tag: Int, body: ByteArray): ByteArray {
        val out = ByteArrayOutputStream()
        out.write(tag)
        val n = body.size
        when {
            n < 0x80 -> out.write(n)
            n < 0x100 -> { out.write(0x81); out.write(n) }
            n < 0x10000 -> { out.write(0x82); out.write(n ushr 8); out.write(n and 0xff) }
            else -> { out.write(0x83); out.write(n ushr 16); out.write((n ushr 8) and 0xff); out.write(n and 0xff) }
        }
        out.write(body)
        return out.toByteArray()
    }

    private fun seq(vararg parts: ByteArray) = tlv(0x30, parts.fold(ByteArray(0)) { a, b -> a + b })
    private fun set(vararg parts: ByteArray) = tlv(0x31, parts.fold(ByteArray(0)) { a, b -> a + b })
    private fun integer(v: BigInteger) = tlv(0x02, v.toByteArray())
    private fun nul() = byteArrayOf(0x05, 0x00)
    private fun bool(v: Boolean) = byteArrayOf(0x01, 0x01, if (v) 0xff.toByte() else 0)
    private fun octets(b: ByteArray) = tlv(0x04, b)
    private fun bits(b: ByteArray, unused: Int = 0) = tlv(0x03, byteArrayOf(unused.toByte()) + b)
    private fun utf8(s: String) = tlv(0x0c, s.toByteArray(Charsets.UTF_8))
    private fun explicit(n: Int, body: ByteArray) = tlv(0xa0 + n, body)

    private fun oid(dotted: String): ByteArray {
        val arcs = dotted.split('.').map { it.toLong() }
        val out = ByteArrayOutputStream()
        out.write((arcs[0] * 40 + arcs[1]).toInt())
        for (arc in arcs.drop(2)) {
            var v = arc
            val stack = ArrayList<Int>()
            stack += (v and 0x7f).toInt()
            v = v ushr 7
            while (v > 0) { stack += ((v and 0x7f) or 0x80).toInt(); v = v ushr 7 }
            for (i in stack.indices.reversed()) out.write(stack[i])
        }
        return tlv(0x06, out.toByteArray())
    }

    private fun time(d: Date): ByteArray {
        val year = SimpleDateFormat("yyyy", Locale.US).apply { timeZone = TimeZone.getTimeZone("UTC") }.format(d).toInt()
        return if (year in 1950..2049) tlv(0x17, SimpleDateFormat("yyMMddHHmmss'Z'", Locale.US).apply { timeZone = TimeZone.getTimeZone("UTC") }.format(d).toByteArray(Charsets.US_ASCII))
        else tlv(0x18, SimpleDateFormat("yyyyMMddHHmmss'Z'", Locale.US).apply { timeZone = TimeZone.getTimeZone("UTC") }.format(d).toByteArray(Charsets.US_ASCII))
    }

    private val SHA256_RSA = "1.2.840.113549.1.1.11"

    fun selfSigned(publicKey: PublicKey, commonName: String, notBefore: Date, notAfter: Date, sign: (ByteArray) -> ByteArray): ByteArray {
        require(publicKey.algorithm == "RSA") { "RSA key required" }
        val serialBytes = ByteArray(16).also { secureRandom.nextBytes(it) }
        serialBytes[0] = (serialBytes[0].toInt() and 0x7f or 0x01).toByte()
        val algorithm = seq(oid(SHA256_RSA), nul())
        val name = seq(set(seq(oid("2.5.4.3"), utf8(commonName))))
        val keyUsage = seq(oid("2.5.29.15"), bool(true), octets(bits(byteArrayOf(0xa0.toByte()), 5)))
        val extendedKeyUsage = seq(oid("2.5.29.37"), octets(seq(oid("1.3.6.1.5.5.7.3.1"), oid("1.3.6.1.5.5.7.3.2"))))
        val tbs = seq(
            explicit(0, integer(BigInteger.valueOf(2))),
            integer(BigInteger(1, serialBytes)),
            algorithm,
            name,
            seq(time(notBefore), time(notAfter)),
            name,
            publicKey.encoded,
            explicit(3, seq(extendedKeyUsage, keyUsage)),
        )
        return seq(tbs, algorithm, bits(sign(tbs)))
    }
}
