package daste.sync

import java.io.ByteArrayInputStream
import java.security.KeyPairGenerator
import java.security.Signature
import java.security.cert.CertificateFactory
import java.security.cert.X509Certificate
import java.util.Collections
import java.util.Date

object TestSupport {
    fun credential(name: String): LocalCredential {
        val pair = KeyPairGenerator.getInstance("RSA").apply { initialize(2048) }.generateKeyPair()
        val now = System.currentTimeMillis()
        val der = CertBuilder.selfSigned(pair.public, "Daste $name", Date(now - 3_600_000), Date(now + 20L * 365 * 86_400_000)) { tbs ->
            Signature.getInstance("SHA256withRSA").run { initSign(pair.private); update(tbs); sign() }
        }
        val cert = CertificateFactory.getInstance("X.509").generateCertificate(ByteArrayInputStream(der)) as X509Certificate
        cert.verify(pair.public)
        return LocalCredential(pair.private, cert)
    }
}

/** In-memory store for tests: a queue of outgoing items and a receipt journal. */
class MemoryStore(private val local: DeviceIdentity) : SyncStore {
    val outgoing = Collections.synchronizedList(ArrayList<Outgoing>())
    val received = Collections.synchronizedList(ArrayList<Pair<Wire.Message, Clip.Payload?>>())
    private val receipts = HashMap<String, Wire.Message>()
    private var seq = 0L
    @Volatile var nextClaimFails = false

    fun queueText(text: String) = synchronized(this) {
        outgoing += Outgoing(newWireId(), local.id, newWireId(), ++seq, Wire.textBytes(text), null)
    }

    fun queuePng(bytes: ByteArray) = synchronized(this) {
        outgoing += Outgoing(newWireId(), local.id, newWireId(), ++seq, null, Clip.encode(Clip.png(bytes)))
    }

    override fun claim(nowMillis: Long): Outgoing? = synchronized(this) { outgoing.firstOrNull() }
    override fun finish(item: Outgoing) { synchronized(this) { outgoing.remove(item) } }
    override fun skip(item: Outgoing) { synchronized(this) { outgoing.remove(item) } }
    override fun receive(message: Wire.Message, protocol: Wire.Protocol, payload: Clip.Payload?): ReceiveResult = synchronized(this) {
        val prior = receipts[message.event]
        if (prior != null) return if (prior.sameEvent(message) && prior.data.contentEquals(message.data)) ReceiveResult.REPLAY else ReceiveResult.REJECTED
        receipts[message.event] = message
        received += message to payload
        ReceiveResult.APPLIED
    }
}
