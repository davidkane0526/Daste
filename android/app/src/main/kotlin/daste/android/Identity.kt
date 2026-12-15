package daste.android

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import daste.sync.CertBuilder
import daste.sync.DeviceIdentity
import daste.sync.LocalCredential
import daste.sync.newWireId
import java.io.ByteArrayInputStream
import java.security.KeyPairGenerator
import java.security.KeyStore
import java.security.PrivateKey
import java.security.Signature
import java.security.cert.CertificateFactory
import java.security.cert.X509Certificate
import java.util.Date
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/**
 * This phone's sync identity. The RSA key never leaves the Android Keystore;
 * only its self-signed certificate (public) and the device ID are kept in
 * preferences. The certificate profile matches WindowsLocalCertificateStore.h:
 * CN=Daste-<id>, RSA 2048, SHA256withRSA, server+client auth.
 */
class Identity(context: Context) {
    private val prefs = context.getSharedPreferences("identity", Context.MODE_PRIVATE)
    private val keyStore = KeyStore.getInstance(KEYSTORE).apply { load(null) }

    @Volatile private var cached: Pair<DeviceIdentity, LocalCredential>? = null

    /** Creates the identity on first use. Slow (key generation), call off the main thread. */
    @Synchronized
    fun load(): Pair<DeviceIdentity, LocalCredential> {
        cached?.let { return it }
        val id = prefs.getString("id", null) ?: newWireId().also { prefs.edit().putString("id", it).commit() }
        val key = keyStore.getKey(TLS_ALIAS, null) as? PrivateKey
        val certB64 = prefs.getString("cert", null)
        val credential = if (key != null && certB64 != null) {
            LocalCredential(key, parse(Base64.decode(certB64, Base64.NO_WRAP)))
        } else create(id)
        val result = DeviceIdentity(id, credential.pin) to credential
        cached = result
        return result
    }

    private fun create(id: String): LocalCredential {
        keyStore.deleteEntry(TLS_ALIAS)
        val generator = KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_RSA, KEYSTORE)
        generator.initialize(
            KeyGenParameterSpec.Builder(TLS_ALIAS, KeyProperties.PURPOSE_SIGN or KeyProperties.PURPOSE_DECRYPT)
                .setKeySize(2048)
                // TLS 1.2 client auth signs a raw digest (NONE + PKCS#1) inside the TLS stack.
                .setDigests(KeyProperties.DIGEST_NONE, KeyProperties.DIGEST_SHA256, KeyProperties.DIGEST_SHA384, KeyProperties.DIGEST_SHA512)
                .setSignaturePaddings(KeyProperties.SIGNATURE_PADDING_RSA_PKCS1, KeyProperties.SIGNATURE_PADDING_RSA_PSS)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE, KeyProperties.ENCRYPTION_PADDING_RSA_PKCS1)
                .setRandomizedEncryptionRequired(false)
                .build()
        )
        val pair = generator.generateKeyPair()
        val now = System.currentTimeMillis()
        val der = CertBuilder.selfSigned(pair.public, "Daste-$id", Date(now - DAY), Date(now + 20L * 365 * DAY)) { tbs ->
            Signature.getInstance("SHA256withRSA").run { initSign(pair.private); update(tbs); sign() }
        }
        val cert = parse(der)
        cert.verify(pair.public)
        prefs.edit().putString("cert", Base64.encodeToString(der, Base64.NO_WRAP)).commit()
        return LocalCredential(pair.private, cert)
    }

    /** Forgets the key, so the next pairing starts with a new certificate. */
    @Synchronized
    fun reset() {
        keyStore.deleteEntry(TLS_ALIAS)
        prefs.edit().clear().commit()
        cached = null
    }

    private fun parse(der: ByteArray) =
        CertificateFactory.getInstance("X.509").generateCertificate(ByteArrayInputStream(der)) as X509Certificate

    companion object {
        private const val KEYSTORE = "AndroidKeyStore"
        private const val TLS_ALIAS = "daste-tls"
        private const val DAY = 86_400_000L
    }
}

/** Keeps small secrets (the relay access key) encrypted with a Keystore AES-GCM key. */
object SecretBox {
    private const val ALIAS = "daste-box"

    private fun key(): SecretKey {
        val ks = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (ks.getKey(ALIAS, null) as? SecretKey)?.let { return it }
        val gen = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
        gen.init(
            KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256)
                .build()
        )
        return gen.generateKey()
    }

    fun seal(plain: String): String {
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(Cipher.ENCRYPT_MODE, key())
        val ct = cipher.doFinal(plain.toByteArray(Charsets.UTF_8))
        return Base64.encodeToString(cipher.iv + ct, Base64.NO_WRAP)
    }

    fun open(sealed: String): String? = try {
        val all = Base64.decode(sealed, Base64.NO_WRAP)
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(Cipher.DECRYPT_MODE, key(), GCMParameterSpec(128, all, 0, 12))
        String(cipher.doFinal(all, 12, all.size - 12), Charsets.UTF_8)
    } catch (e: Exception) { null }
}
