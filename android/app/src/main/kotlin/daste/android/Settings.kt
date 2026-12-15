package daste.android

import android.content.Context
import daste.sync.DeviceIdentity
import daste.sync.LiveMode
import daste.sync.PeerRoute
import daste.sync.Relay
import daste.sync.privateIpv4
import daste.sync.relayHostValid

/** The one paired PC, as stored after a successful invitation. */
data class Peer(
    val identity: DeviceIdentity,
    val mode: LiveMode,
    val relayHost: String?,
    val relayPort: Int,
    val relayKey: String?,
    val directHost: String?,
    val directPort: Int,
    val pairedAt: Long,
) {
    val route: PeerRoute
        get() = PeerRoute(
            relay = if (relayHost != null && relayKey != null) Relay.Target(relayHost, relayPort, relayKey) else null,
            directHost = directHost,
            directPort = directPort,
        )
}

class Settings(context: Context) {
    private val prefs = context.getSharedPreferences("settings", Context.MODE_PRIVATE)

    var syncEnabled: Boolean
        get() = prefs.getBoolean("sync", true)
        set(v) { prefs.edit().putBoolean("sync", v).apply() }

    /** Off by default: the platform contract says received clips are not written to the clipboard unless the user opts in. */
    var receiveToClipboard: Boolean
        get() = prefs.getBoolean("receive_clipboard", false)
        set(v) { prefs.edit().putBoolean("receive_clipboard", v).apply() }

    fun peer(): Peer? {
        val id = prefs.getString("peer_id", null) ?: return null
        val pin = prefs.getString("peer_pin", null) ?: return null
        val mode = LiveMode.entries.firstOrNull { it.code == prefs.getInt("peer_mode", -1) } ?: return null
        val key = prefs.getString("relay_key", null)?.let { SecretBox.open(it) }
        return Peer(
            identity = DeviceIdentity(id, pin),
            mode = mode,
            relayHost = prefs.getString("relay_host", null),
            relayPort = prefs.getInt("relay_port", 0),
            relayKey = key,
            directHost = prefs.getString("direct_host", null),
            directPort = prefs.getInt("direct_port", 0),
            pairedAt = prefs.getLong("paired_at", 0),
        ).takeIf { it.identity.valid }
    }

    /** Durable before return: called inside the pairing handshake, before COMMITTED is sent. */
    fun savePeer(peer: Peer) {
        val e = prefs.edit()
            .putString("peer_id", peer.identity.id)
            .putString("peer_pin", peer.identity.pin)
            .putInt("peer_mode", peer.mode.code)
            .putLong("paired_at", peer.pairedAt)
        writeRoutes(e, peer)
        if (!e.commit()) throw java.io.IOException("could not save the paired device")
    }

    fun saveRoutes(peer: Peer) {
        val e = prefs.edit()
        writeRoutes(e, peer)
        e.apply()
    }

    private fun writeRoutes(e: android.content.SharedPreferences.Editor, peer: Peer) {
        if (peer.relayHost != null && peer.relayKey != null) {
            e.putString("relay_host", peer.relayHost).putInt("relay_port", peer.relayPort).putString("relay_key", SecretBox.seal(peer.relayKey))
        } else e.remove("relay_host").remove("relay_port").remove("relay_key")
        if (peer.directHost != null) e.putString("direct_host", peer.directHost).putInt("direct_port", peer.directPort)
        else e.remove("direct_host").remove("direct_port")
    }

    fun forgetPeer() {
        prefs.edit().remove("peer_id").remove("peer_pin").remove("peer_mode").remove("paired_at")
            .remove("relay_host").remove("relay_port").remove("relay_key").remove("direct_host").remove("direct_port").commit()
    }

    companion object {
        fun validRelay(host: String, port: Int, key: String) =
            relayHostValid(host) && port in 1..65535 && key.length == 64 && key.all { it in '0'..'9' || it in 'a'..'f' }

        fun validDirect(host: String, port: Int) = privateIpv4(host) && port in 1..65535
    }
}
