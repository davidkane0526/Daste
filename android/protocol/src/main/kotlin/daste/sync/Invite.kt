package daste.sync

/** What a pairing negotiated. The number is the LIVE protocol revision. */
enum class LiveMode(val code: Int, val live: Int) {
    TEXT(0, 2),
    TEXT_AND_IMAGES(1, 3),
    TEXT_IMAGES_RICH(2, 4);

    val images: Boolean get() = this != TEXT
    val richText: Boolean get() = this == TEXT_IMAGES_RICH

    companion object {
        fun fromCode(code: Int): LiveMode? = entries.firstOrNull { it.code == code }
    }
}

/**
 * A Daste invitation code created on a Windows PC (DK/Services/PairingInvite.h).
 * DASTE2 points at the inviter's private (LAN or Tailscale) address, DASTE3 at
 * the user's relay server and carries the relay access key.
 */
data class Invite(
    val inviter: DeviceIdentity,
    val address: String,
    val port: Int,
    val expires: Long,
    val secret: String,
    val mode: LiveMode,
    val relay: Boolean,
    val relayKey: String,
) {
    /** Direct invitations use a separate enrollment port next to the sync port. */
    val enrollmentPort: Int get() = if (relay) port else if (port < 65535) port + 1 else 0

    fun valid(now: Long): Boolean {
        val endpoint = if (relay) relayHostValid(address) && validPin(relayKey) && relayKey != secret && relayKey != inviter.pin
        else privateIpv4(address) && relayKey.isEmpty()
        return inviter.valid && endpoint && port in 1..65535 && enrollmentPort != 0 &&
            validPin(secret) && secret != inviter.pin && now > 0 && expires > now && expires - now <= LIFETIME_SECONDS
    }

    fun encode(): String {
        val head = if (relay) "DASTE3" else "DASTE2"
        val base = "$head|$address|$port|$expires|${inviter.id}|${inviter.pin}|$secret|${mode.code}"
        return if (relay) "$base|$relayKey" else base
    }

    companion object {
        const val LIFETIME_SECONDS = 7L * 24 * 60 * 60

        fun nowSeconds(): Long = System.currentTimeMillis() / 1000

        /** Returns null for anything the Windows decoder would reject. */
        fun decode(raw: String, now: Long = nowSeconds()): Invite? {
            val code = raw.trim()
            if (code.length > 512) return null
            val relay = code.startsWith("DASTE3|")
            val fields = code.split('|')
            if (fields.size != (if (relay) 9 else 8)) return null
            if (fields[0] != (if (relay) "DASTE3" else "DASTE2")) return null
            val portText = fields[2]
            val expiryText = fields[3]
            if (portText.isEmpty() || portText.length > 5 || !portText.all { it in '0'..'9' }) return null
            if (expiryText.isEmpty() || expiryText.length > 12 || !expiryText.all { it in '0'..'9' }) return null
            val mode = when (fields[7]) { "0" -> LiveMode.TEXT; "1" -> LiveMode.TEXT_AND_IMAGES; "2" -> LiveMode.TEXT_IMAGES_RICH; else -> return null }
            val port = portText.toInt()
            if (port !in 1..65535) return null
            val invite = Invite(
                inviter = DeviceIdentity(fields[4], fields[5]),
                address = fields[1],
                port = port,
                expires = expiryText.toLong(),
                secret = fields[6],
                mode = mode,
                relay = relay,
                relayKey = if (relay) fields[8] else "",
            )
            return if (invite.valid(now)) invite else null
        }
    }
}

/** Private IPv4 rule from DK/Services/SyncDeviceConfig.h (LAN, loopback, Tailscale CGNAT). */
fun privateIpv4(s: String): Boolean {
    val o = ipv4Octets(s) ?: return false
    return o[0] == 10 || o[0] == 127 || (o[0] == 100 && o[1] in 64..127) || (o[0] == 172 && o[1] in 16..31) || (o[0] == 192 && o[1] == 168)
}

private fun ipv4Octets(s: String): IntArray? {
    val parts = s.split('.')
    if (parts.size != 4) return null
    val out = IntArray(4)
    for (i in 0 until 4) {
        val p = parts[i]
        if (p.isEmpty() || p.length > 3 || (p.length > 1 && p[0] == '0') || !p.all { it in '0'..'9' }) return null
        out[i] = p.toInt()
        if (out[i] > 255) return null
    }
    return out
}

/** Relay host: lowercase DNS name with a dot, or a unicast public-looking IPv4 address. */
fun relayHostValid(s: String): Boolean {
    if (s.isEmpty() || s.length > 100 || s.first() == '.' || s.last() == '.' || s.first() == '-' || s == "relay") return false
    var digitsAndDots = true
    var label = 0
    for (c in s) {
        if (c == '.') { if (label == 0) return false; label = 0; continue }
        if (!(c in 'a'..'z' || c in '0'..'9' || c == '-')) return false
        if (++label > 63) return false
        if (c !in '0'..'9') digitsAndDots = false
    }
    if (!digitsAndDots) return s.contains('.')
    val o = ipv4Octets(s) ?: return false
    return o[0] != 0 && o[0] < 224
}
