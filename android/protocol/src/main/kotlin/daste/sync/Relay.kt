package daste.sync

import java.io.IOException
import java.net.InetSocketAddress
import java.net.Socket
import java.net.SocketTimeoutException

/**
 * Client for the user's own relay (server/relay/daste_relay.py, DASTE-RELAY/1).
 * The relay only joins two outbound TCP connections; the mutually pinned TLS
 * runs end to end inside the joined stream. The access key is proven by HMAC.
 */
object Relay {
    enum class Role(val letter: String) { LISTEN("L"), CONNECT("C") }
    enum class Wait { PAIRED, PENDING, FAILED, DENIED, NO_PEER }

    data class Target(val host: String, val port: Int, val key: String) {
        val valid: Boolean get() = relayHostValid(host) && port in 1..65535 && validPin(key)
    }

    fun inviteRoom(secret: String) = sha256Hex("DASTE-RELAY-ROOM/1|invite|$secret")
    fun syncRoom(listenerPin: String, connectorPin: String) = sha256Hex("DASTE-RELAY-ROOM/1|sync|$listenerPin|$connectorPin")
    fun mac(key: String, nonce: String, role: Role, room: String) = hmacSha256Hex(key, "DASTE-RELAY/1|$nonce|${role.letter}|$room")

    private fun readLine(socket: Socket): String {
        val input = socket.getInputStream()
        val line = StringBuilder()
        while (true) {
            val b = input.read()
            if (b < 0) throw IOException("relay closed")
            if (b == '\n'.code) return line.toString()
            if (b < 32 || b > 126 || line.length >= 128) throw ProtocolException("relay line")
            line.append(b.toChar())
        }
    }

    /** Connects and authenticates; the returned socket waits for its partner. */
    fun dial(target: Target, role: Role, room: String, timeoutMillis: Int): Socket {
        if (!target.valid || !validPin(room)) throw ProtocolException("relay configuration")
        val socket = Socket()
        try {
            socket.tcpNoDelay = true
            socket.keepAlive = true
            socket.connect(InetSocketAddress(target.host, target.port), timeoutMillis)
            socket.soTimeout = timeoutMillis
            val out = socket.getOutputStream()
            out.write("DASTE-RELAY/1\n".toByteArray(Charsets.US_ASCII)); out.flush()
            val nonce = readLine(socket)
            if (nonce.length != 70 || !nonce.startsWith("NONCE ")) throw ProtocolException("relay nonce")
            val value = nonce.substring(6)
            if (!validPin(value)) throw ProtocolException("relay nonce")
            out.write("${role.letter} $room ${mac(target.key, value, role, room)}\n".toByteArray(Charsets.US_ASCII)); out.flush()
            return socket
        } catch (e: IOException) {
            try { socket.close() } catch (_: IOException) {}
            throw e
        }
    }

    /**
     * Waits for PAIRED. Keepalive dots are skipped; bytes are read one at a
     * time so no TLS byte is consumed.
     */
    fun await(socket: Socket, timeoutMillis: Int): Wait {
        val input = socket.getInputStream()
        val line = StringBuilder()
        val end = System.nanoTime() + timeoutMillis * 1_000_000L
        while (true) {
            val left = ((end - System.nanoTime()) / 1_000_000L).toInt()
            if (left <= 0) return if (line.isEmpty()) Wait.PENDING else Wait.FAILED
            socket.soTimeout = left
            val b = try { input.read() } catch (_: SocketTimeoutException) { if (line.isEmpty()) return Wait.PENDING else -2 }
            if (b == -2) continue
            if (b < 0) return Wait.FAILED
            if (b == '.'.code && line.isEmpty()) continue
            if (b == '\n'.code) return when (line.toString()) {
                "PAIRED" -> Wait.PAIRED
                "DENIED" -> Wait.DENIED
                "NO_PEER" -> Wait.NO_PEER
                else -> Wait.FAILED
            }
            if (line.length >= 16) return Wait.FAILED
            line.append(b.toChar())
        }
    }
}
