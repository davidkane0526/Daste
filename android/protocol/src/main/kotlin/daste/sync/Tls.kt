package daste.sync

import java.net.Socket
import java.security.MessageDigest
import java.security.Principal
import java.security.PrivateKey
import java.security.cert.CertificateException
import java.security.cert.X509Certificate
import javax.net.ssl.SSLContext
import javax.net.ssl.SSLEngine
import javax.net.ssl.SSLSocket
import javax.net.ssl.X509ExtendedKeyManager
import javax.net.ssl.X509ExtendedTrustManager

/** This device's certificate and its private key (possibly hardware-backed). */
class LocalCredential(val privateKey: PrivateKey, val certificate: X509Certificate) {
    val pin: String = certificatePin(certificate)
}

fun certificatePin(cert: X509Certificate): String = MessageDigest.getInstance("SHA-256").digest(cert.encoded).toHex()

/**
 * Mutually authenticated TLS 1.2 with exact certificate pins, matching
 * SchannelHandshake.h. There is no PKI or hostname trust and no fallback:
 * the peer's whole DER certificate must hash to the expected pin.
 */
object PinnedTls {
    private const val ALIAS = "daste"

    private class KeyManager(private val local: LocalCredential) : X509ExtendedKeyManager() {
        private fun rsa(keyTypes: Array<out String>?) = keyTypes?.any { it.contains("RSA") } != false
        override fun chooseClientAlias(keyType: Array<out String>?, issuers: Array<out Principal>?, socket: Socket?) = if (rsa(keyType)) ALIAS else null
        override fun chooseEngineClientAlias(keyType: Array<out String>?, issuers: Array<out Principal>?, engine: SSLEngine?) = if (rsa(keyType)) ALIAS else null
        override fun chooseServerAlias(keyType: String?, issuers: Array<out Principal>?, socket: Socket?) = if (keyType == null || keyType.contains("RSA")) ALIAS else null
        override fun chooseEngineServerAlias(keyType: String?, issuers: Array<out Principal>?, engine: SSLEngine?) = if (keyType == null || keyType.contains("RSA")) ALIAS else null
        override fun getClientAliases(keyType: String?, issuers: Array<out Principal>?) = arrayOf(ALIAS)
        override fun getServerAliases(keyType: String?, issuers: Array<out Principal>?) = arrayOf(ALIAS)
        override fun getCertificateChain(alias: String?) = if (alias == ALIAS) arrayOf(local.certificate) else null
        override fun getPrivateKey(alias: String?) = if (alias == ALIAS) local.privateKey else null
    }

    /** Verifies the exact pin, or records the presented pin when [expected] is null (enrollment server only). */
    private class PinTrust(private val expected: String?) : X509ExtendedTrustManager() {
        @Volatile var presented: String? = null
        private fun check(chain: Array<out X509Certificate>?) {
            val leaf = chain?.firstOrNull() ?: throw CertificateException("no certificate")
            leaf.checkValidity()
            val pin = certificatePin(leaf)
            if (expected != null && !secretEquals(pin, expected)) throw CertificateException("certificate pin mismatch")
            presented = pin
        }
        override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?) = check(chain)
        override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?) = check(chain)
        override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?, socket: Socket?) = check(chain)
        override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?, socket: Socket?) = check(chain)
        override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?, engine: SSLEngine?) = check(chain)
        override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?, engine: SSLEngine?) = check(chain)
        override fun getAcceptedIssuers(): Array<X509Certificate> = arrayOf()
    }

    class Session(val channel: Channel, val remotePin: String)

    private fun finish(ssl: SSLSocket, trust: PinTrust, local: LocalCredential, timeoutMillis: Int): Session {
        try {
            ssl.soTimeout = timeoutMillis
            ssl.enabledProtocols = arrayOf("TLSv1.2")
            ssl.startHandshake()
            val session = ssl.session
            val remote = trust.presented ?: throw CertificateException("peer not verified")
            val peer = session.peerCertificates.firstOrNull() as? X509Certificate ?: throw CertificateException("no peer certificate")
            val sentOwn = session.localCertificates?.firstOrNull() as? X509Certificate
            if (session.protocol != "TLSv1.2" || certificatePin(peer) != remote || sentOwn == null || certificatePin(sentOwn) != local.pin)
                throw CertificateException("session verification failed")
            return Session(Channel(ssl), remote)
        } catch (e: Exception) {
            try { ssl.close() } catch (_: Exception) {}
            throw e
        }
    }

    private fun context(local: LocalCredential, trust: PinTrust): SSLContext =
        SSLContext.getInstance("TLS").apply { init(arrayOf(KeyManager(local)), arrayOf(trust), secureRandom) }

    /** Client side over an already connected (direct or relay-joined) socket. */
    fun client(raw: Socket, local: LocalCredential, expectedPin: String, timeoutMillis: Int): Session {
        require(validPin(expectedPin))
        val trust = PinTrust(expectedPin)
        val ssl = context(local, trust).socketFactory.createSocket(raw, "daste-peer", raw.port, true) as SSLSocket
        ssl.useClientMode = true
        return finish(ssl, trust, local, timeoutMillis)
    }

    /** Server side requiring a client certificate; [expectedPin] null accepts any proven certificate (enrollment). */
    fun server(raw: Socket, local: LocalCredential, expectedPin: String?, timeoutMillis: Int): Session {
        val trust = PinTrust(expectedPin)
        val ssl = context(local, trust).socketFactory.createSocket(raw, raw.inetAddress.hostAddress, raw.port, true) as SSLSocket
        ssl.useClientMode = false
        ssl.needClientAuth = true
        return finish(ssl, trust, local, timeoutMillis)
    }
}
