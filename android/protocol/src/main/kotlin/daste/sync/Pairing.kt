package daste.sync

import java.io.IOException
import java.net.InetSocketAddress
import java.net.Socket

/**
 * Joins a Windows invitation (WindowsPairingInvite.h, connector side).
 * The bearer secret is sent only after the inviter's exact certificate is
 * proven by TLS. [commitTrust] must durably store the inviter as a trusted
 * device before COMMITTED is sent, like approveInvitePeer on Windows.
 */
object Pairing {
    class Denied(message: String) : IOException(message)

    fun prefix(invite: Invite) = if (invite.mode.richText) "DASTE-INVITE/2|" else "DASTE-INVITE/1|"

    fun openInviteSocket(invite: Invite, timeoutMillis: Int): Socket {
        if (invite.relay) {
            val target = Relay.Target(invite.address, invite.port, invite.relayKey)
            val socket = Relay.dial(target, Relay.Role.CONNECT, Relay.inviteRoom(invite.secret), timeoutMillis)
            when (val state = Relay.await(socket, timeoutMillis)) {
                Relay.Wait.PAIRED -> return socket
                else -> {
                    socket.close()
                    throw when (state) {
                        Relay.Wait.DENIED -> Denied("relay access key rejected")
                        Relay.Wait.NO_PEER -> IOException("inviter is not waiting on the relay")
                        else -> IOException("relay unavailable")
                    }
                }
            }
        }
        val socket = Socket()
        try {
            socket.tcpNoDelay = true
            socket.connect(InetSocketAddress(invite.address, invite.enrollmentPort), timeoutMillis)
            return socket
        } catch (e: IOException) {
            socket.close(); throw e
        }
    }

    fun join(
        invite: Invite,
        local: DeviceIdentity,
        credential: LocalCredential,
        commitTrust: (DeviceIdentity) -> Unit,
        timeoutMillis: Int = 20_000,
        now: Long = Invite.nowSeconds(),
    ): DeviceIdentity {
        if (!invite.valid(now)) throw Denied("invitation expired or invalid")
        if (!local.valid || local.pin != credential.pin || local.id == invite.inviter.id || local.pin == invite.inviter.pin) throw Denied("local identity")
        val session = PinnedTls.client(openInviteSocket(invite, timeoutMillis), credential, invite.inviter.pin, timeoutMillis)
        val channel = session.channel
        try {
            val end = channel.deadlineIn(timeoutMillis.toLong())
            val p = prefix(invite)
            InviteFrame.send(channel, "$p${invite.secret}|${local.id}|${local.pin}", end)
            if (InviteFrame.receive(channel, end) != "${p}ACCEPTED") throw Denied("invitation not accepted")
            commitTrust(invite.inviter)
            InviteFrame.send(channel, "${p}COMMITTED", end)
            if (InviteFrame.receive(channel, end) != "${p}READY") throw IOException("inviter did not confirm")
            return invite.inviter
        } finally {
            channel.close()
        }
    }
}
