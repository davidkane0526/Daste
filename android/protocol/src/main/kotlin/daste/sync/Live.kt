package daste.sync

import java.io.IOException

/** One local clip waiting for this peer's final Applied ACK. */
class Outgoing(
    val event: String,
    val origin: String,
    val objectId: String,
    val seq: Long,
    /** UTF-16LE with terminating NUL, or null for a DCP1 payload. */
    val text: ByteArray?,
    val payload: ByteArray?,
)

enum class ReceiveResult { APPLIED, REPLAY, QUARANTINED, REJECTED }

/** Storage owned by the app. Implementations must be durable before returning. */
interface SyncStore {
    /** Next item due for this peer; persists a retry backoff before returning. */
    fun claim(nowMillis: Long): Outgoing?
    /** The peer durably applied [item]; remove it from the queue. */
    fun finish(item: Outgoing)
    /** The item can never be sent in this session's mode; drop it for this peer. */
    fun skip(item: Outgoing)
    /** Store a received create. Text is UTF-16LE; payload is a decoded DCP1 envelope. */
    fun receive(message: Wire.Message, protocol: Wire.Protocol, payload: Clip.Payload?): ReceiveResult
}

interface SessionEvents {
    fun online() {}
    fun heartbeat() {}
    fun sent() {}
    fun received() {}
    fun quarantined() {}
}

/**
 * LiveSessionEngine.h + AutomaticSyncEngine.h. [server] is the listening
 * (inviter) side; Android always connects, the server role exists for tests.
 */
class LiveSession(
    private val channel: Channel,
    private val mode: LiveMode,
    private val local: DeviceIdentity,
    private val peer: DeviceIdentity,
    private val server: Boolean,
    private val store: SyncStore,
    private val events: SessionEvents = object : SessionEvents {},
    /** Waits between client rounds; returns false to end the session. */
    private val pause: (Long) -> Boolean = { Thread.sleep(it); true },
    private val running: () -> Boolean = { true },
) {
    private val frameLimit = LiveFrame.limit(mode.images)

    val context: String = run {
        require(local.valid && peer.valid && local.id != peer.id && local.pin != peer.pin)
        val initiator = if (server) peer else local
        val responder = if (server) local else peer
        "DASTE-LIVE/${mode.live} ${initiator.id} ${responder.id} "
    }

    private fun ascii(s: String) = s.toByteArray(Charsets.US_ASCII)

    private fun expect(s: String, end: Channel.Deadline) {
        val want = ascii(s)
        if (!channel.readExact(want.size, end).contentEquals(want)) throw ProtocolException("heartbeat mismatch")
    }

    fun heartbeat(seq: Long) {
        val end = channel.deadlineIn(6_000)
        val ping = "${context}PING $seq"
        val pong = "${context}PONG $seq"
        val ack = "${context}ACK $seq"
        if (server) { expect(ping, end); channel.send(ascii(pong), end); expect(ack, end) }
        else { channel.send(ascii(ping), end); expect(pong, end); channel.send(ascii(ack), end) }
    }

    private fun sendFrame(bytes: ByteArray, end: Channel.Deadline) = LiveFrame.send(channel, bytes, frameLimit, end)

    fun sendTurn(end: Channel.Deadline) {
        val item = store.claim(System.currentTimeMillis())
        if (item == null) { sendFrame(ByteArray(0), end); return }
        if (item.origin != local.id || item.seq <= 0) throw ProtocolException("queued item origin")
        val protocol: Wire.Protocol
        val data: ByteArray
        if (item.text != null) {
            if (item.text.size > Clip.AUTO_TEXT_LIMIT || !Wire.validText(item.text) || Privacy.containsInvitation(item.text)) {
                store.skip(item); sendFrame(ByteArray(0), end); return
            }
            protocol = Wire.Protocol.TEXT_V1; data = item.text
        } else {
            val payload = item.payload?.let { Clip.decode(it) }
            if (payload == null || !mode.images || !Clip.autoImage(payload)) { store.skip(item); sendFrame(ByteArray(0), end); return }
            protocol = Wire.Protocol.PAYLOAD_V2; data = item.payload
        }
        val message = Wire.Message(true, item.event, item.origin, item.objectId, item.seq, data)
        val encoded = Wire.encode(message, protocol) ?: run { store.skip(item); sendFrame(ByteArray(0), end); return }
        sendFrame(encoded, end)
        val reply = LiveFrame.receive(channel, frameLimit, end)
        val ack = Wire.decode(reply, protocol) ?: throw ProtocolException("bad ack")
        if (ack.create || !ack.sameEvent(message)) throw ProtocolException("ack mismatch")
        if (ack.stage == Wire.AckStage.QUARANTINED) { events.quarantined(); return }
        store.finish(item)
        events.sent()
    }

    fun receiveTurn(end: Channel.Deadline) {
        val encoded = LiveFrame.receive(channel, frameLimit, end)
        if (encoded.isEmpty()) return
        if (encoded.size < Wire.HEADER) throw ProtocolException("short frame")
        val rich = Wire.versionOf(encoded) == 2
        if (rich && !mode.images) throw ProtocolException("payload in text mode")
        val protocol = if (rich) Wire.Protocol.PAYLOAD_V2 else Wire.Protocol.TEXT_V1
        val m = Wire.decode(encoded, protocol) ?: throw ProtocolException("bad message")
        if (!m.create || m.origin != peer.id) throw ProtocolException("unexpected origin")
        var payload: Clip.Payload? = null
        if (rich) {
            payload = Clip.decode(m.data) ?: throw ProtocolException("bad payload")
            if (!(Clip.autoImage(payload) || (mode.richText && Clip.autoRichText(payload)))) throw ProtocolException("payload not allowed")
        } else if (m.data.size > Clip.AUTO_TEXT_LIMIT) throw ProtocolException("text too large")
        val result = store.receive(m, protocol, payload)
        if (result == ReceiveResult.REJECTED) throw ProtocolException("receive rejected")
        if (result == ReceiveResult.APPLIED) events.received()
        val stage = if (result == ReceiveResult.APPLIED || result == ReceiveResult.REPLAY) Wire.AckStage.APPLIED else Wire.AckStage.QUARANTINED
        sendFrame(Wire.encode(m.ack(stage), protocol)!!, end)
    }

    /** Runs until the channel fails, [running] turns false or [pause] declines. */
    fun run() {
        try {
            var seq = 1L
            while (running()) {
                heartbeat(seq)
                if (seq == 1L) events.online()
                events.heartbeat()
                val end = channel.deadlineIn(if (mode.images) 30_000 else 10_000)
                if (server) { receiveTurn(end); sendTurn(end) } else { sendTurn(end); receiveTurn(end) }
                seq++
                if (!server && !pause(2_000)) break
            }
        } finally {
            channel.close()
        }
    }
}

object Privacy {
    /** AutoPayloadPolicy.h: never forward an invitation code automatically. */
    fun containsInvitation(utf16: ByteArray): Boolean {
        val text = String(utf16, Charsets.UTF_16LE)
        return text.contains("DASTE2|") || text.contains("DASTE3|")
    }
}

/** Exponential reconnect delay, reset after a verified session (ReconnectBackoff.h spirit). */
class Backoff(private val minMillis: Long = 1_000, private val maxMillis: Long = 60_000) {
    private var next = minMillis
    fun reset() { next = minMillis }
    fun nextDelay(): Long = next.also { next = minOf(maxMillis, next * 2) }
}

/** Ways to reach a paired Windows PC. Android always dials out. */
data class PeerRoute(val relay: Relay.Target?, val directHost: String?, val directPort: Int) {
    val hasDirect: Boolean get() = directHost != null && privateIpv4(directHost) && directPort in 1..65535
}

enum class RouteKind { RELAY, DIRECT }

/** Opens an authenticated LIVE channel, preferring the relay like Windows does. */
class Connector(private val credential: LocalCredential, private val local: DeviceIdentity, private val peer: DeviceIdentity) {
    class Opened(val channel: Channel, val route: RouteKind)

    var lastError: String? = null
        private set

    private fun relay(target: Relay.Target, timeout: Int): Opened {
        val socket = Relay.dial(target, Relay.Role.CONNECT, Relay.syncRoom(peer.pin, local.pin), timeout)
        val state = Relay.await(socket, timeout)
        if (state != Relay.Wait.PAIRED) {
            socket.close()
            throw IOException(when (state) { Relay.Wait.DENIED -> "relay-denied"; Relay.Wait.NO_PEER -> "relay-no-peer"; else -> "relay-unavailable" })
        }
        return Opened(PinnedTls.client(socket, credential, peer.pin, timeout).channel, RouteKind.RELAY)
    }

    private fun direct(host: String, port: Int, timeout: Int): Opened {
        val socket = java.net.Socket()
        try {
            socket.tcpNoDelay = true
            socket.connect(java.net.InetSocketAddress(host, port), timeout)
        } catch (e: IOException) { socket.close(); throw e }
        return Opened(PinnedTls.client(socket, credential, peer.pin, timeout).channel, RouteKind.DIRECT)
    }

    fun open(route: PeerRoute, timeout: Int = 10_000): Opened {
        var failure: IOException? = null
        route.relay?.takeIf { it.valid }?.let { target ->
            try { return relay(target, timeout) } catch (e: IOException) { failure = e }
        }
        if (route.hasDirect) {
            try { return direct(route.directHost!!, route.directPort, timeout) } catch (e: IOException) { failure = e }
        }
        lastError = failure?.message ?: "no-route"
        throw failure ?: IOException("no-route")
    }
}
