package daste.sync

import java.io.File
import java.net.ServerSocket
import java.net.Socket
import java.nio.file.Files
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import kotlin.concurrent.thread
import kotlin.test.AfterTest
import kotlin.test.BeforeTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertTrue

/**
 * Android joins and syncs with a test inviter that follows the Windows
 * listener's message order (WindowsPairingInvite.h, LiveSessionEngine.h),
 * through the repository's real relay server and over a direct socket.
 * This is not a substitute for testing against the real Windows app.
 */
class EndToEndTest {
    private lateinit var relay: Process
    private var relayPort = 0
    private val key = newSecretHex()
    private lateinit var dir: File

    private val windowsCred = TestSupport.credential("windows")
    private val androidCred = TestSupport.credential("android")
    private val windows = DeviceIdentity("winpc-" + newWireId().take(8), windowsCred.pin)
    private val android = DeviceIdentity(newWireId(), androidCred.pin)

    @BeforeTest fun startRelay() {
        dir = Files.createTempDirectory("daste-relay").toFile()
        val keyFile = File(dir, "key").apply { writeText(key + "\n") }
        val portFile = File(dir, "port")
        val script = System.getProperty("daste.relayScript")
        relay = ProcessBuilder("python3", script, "--host", "127.0.0.1", "--port", "0", "--key-file", keyFile.path, "--port-file", portFile.path)
            .redirectErrorStream(true).redirectOutput(File(dir, "log")).start()
        val until = System.currentTimeMillis() + 10_000
        while (!portFile.exists() && System.currentTimeMillis() < until) Thread.sleep(50)
        relayPort = portFile.readText().trim().toInt()
    }

    @AfterTest fun stopRelay() {
        relay.destroy(); relay.waitFor(5, TimeUnit.SECONDS); dir.deleteRecursively()
    }

    private fun invite(relayMode: Boolean, mode: LiveMode, directPort: Int = 0) = Invite(
        windows, if (relayMode) "127.0.0.1" else "127.0.0.1", if (relayMode) relayPort else directPort,
        Invite.nowSeconds() + 3600, newSecretHex(), mode, relayMode, if (relayMode) key else "",
    )

    /** The Windows inviter's enrollment side. */
    private fun enrollAsInviter(socket: Socket, inv: Invite): DeviceIdentity {
        val session = PinnedTls.server(socket, windowsCred, null, 15_000)
        val ch = session.channel
        val end = ch.deadlineIn(15_000)
        val p = Pairing.prefix(inv)
        val claim = InviteFrame.receive(ch, end)
        require(claim.startsWith(p))
        val fields = claim.removePrefix(p).split('|')
        require(fields.size == 3 && fields[0] == inv.secret)
        val peer = DeviceIdentity(fields[1], fields[2])
        require(peer.valid && peer.pin == session.remotePin) { "claimed pin must be the proven certificate" }
        InviteFrame.send(ch, "${p}ACCEPTED", end)
        require(InviteFrame.receive(ch, end) == "${p}COMMITTED")
        InviteFrame.send(ch, "${p}READY", end)
        ch.close()
        return peer
    }

    private fun relayTarget() = Relay.Target("127.0.0.1", relayPort, key)

    @Test fun pairsThroughRelayAndSyncsTextAndImages() {
        val inv = invite(true, LiveMode.TEXT_AND_IMAGES)
        val enrolled = AtomicReference<DeviceIdentity>()
        val inviter = thread {
            val s = Relay.dial(relayTarget(), Relay.Role.LISTEN, Relay.inviteRoom(inv.secret), 10_000)
            check(Relay.await(s, 15_000) == Relay.Wait.PAIRED)
            enrolled.set(enrollAsInviter(s, inv))
        }
        Thread.sleep(300)
        val decoded = Invite.decode(inv.encode())!!
        var trusted: DeviceIdentity? = null
        val peer = Pairing.join(decoded, android, androidCred, { trusted = it })
        inviter.join(10_000)
        assertEquals(windows, peer); assertEquals(windows, trusted); assertEquals(android, enrolled.get())

        // Sync session: Windows listens in the sync room, Android connects.
        val winStore = MemoryStore(windows)
        val andStore = MemoryStore(android)
        winStore.queueText("来自 Windows 的文本\r\n第二行")
        andStore.queueText("from Android 📱")
        val png = byteArrayOf(0x89.toByte(), 'P'.code.toByte(), 'N'.code.toByte(), 'G'.code.toByte(), 13, 10, 26, 10, 0, 0, 0, 13)
        andStore.queuePng(png)
        val done = CountDownLatch(1)
        val stop = AtomicBoolean(false)
        val server = thread {
            val s = Relay.dial(relayTarget(), Relay.Role.LISTEN, Relay.syncRoom(windows.pin, android.pin), 10_000)
            check(Relay.await(s, 15_000) == Relay.Wait.PAIRED)
            val session = PinnedTls.server(s, windowsCred, android.pin, 10_000)
            try { LiveSession(session.channel, LiveMode.TEXT_AND_IMAGES, windows, android, true, winStore, running = { !stop.get() }).run() } catch (_: Exception) {}
        }
        Thread.sleep(300)
        val opened = Connector(androidCred, android, windows).open(PeerRoute(relayTarget(), null, 0))
        assertEquals(RouteKind.RELAY, opened.route)
        val client = thread {
            try {
                LiveSession(opened.channel, LiveMode.TEXT_AND_IMAGES, android, windows, false, andStore,
                    pause = { Thread.sleep(200); !(winStore.received.size >= 2 && andStore.received.size >= 1).also { if (it) done.countDown() } }).run()
            } catch (_: Exception) {}
        }
        assertTrue(done.await(30, TimeUnit.SECONDS), "both directions delivered")
        stop.set(true)
        client.join(10_000); server.join(10_000)
        assertEquals("来自 Windows 的文本\r\n第二行", Wire.textOf(andStore.received[0].first.data))
        assertEquals("from Android 📱", Wire.textOf(winStore.received[0].first.data))
        assertTrue(winStore.received[1].second!!.find(Clip.Format.PNG)!!.bytes.contentEquals(png))
        assertTrue(andStore.outgoing.isEmpty() && winStore.outgoing.isEmpty(), "final ACKs released both queues")
    }

    @Test fun directPairingRejectsWrongInviterCertificate() {
        val impostor = TestSupport.credential("impostor")
        ServerSocket(0, 1, java.net.InetAddress.getLoopbackAddress()).use { listener ->
            val inv = invite(false, LiveMode.TEXT, listener.localPort - 1)
            val t = thread { try { listener.accept().use { PinnedTls.server(it, impostor, null, 5_000) } } catch (_: Exception) {} }
            assertFailsWith<Exception> { Pairing.join(inv, android, androidCred, { error("must not trust") }, 5_000) }
            t.join(5_000)
        }
    }

    @Test fun directSyncTextOnly() {
        ServerSocket(0, 1, java.net.InetAddress.getLoopbackAddress()).use { listener ->
            val winStore = MemoryStore(windows)
            val andStore = MemoryStore(android)
            andStore.queueText("only text")
            andStore.queuePng(byteArrayOf(1, 2, 3)) // not allowed in LIVE/2: skipped, never sent
            val server = thread {
                try {
                    listener.accept().let { LiveSession(PinnedTls.server(it, windowsCred, android.pin, 5_000).channel, LiveMode.TEXT, windows, android, true, winStore).run() }
                } catch (_: Exception) {}
            }
            val opened = Connector(androidCred, android, windows).open(PeerRoute(null, "127.0.0.1", listener.localPort))
            assertEquals(RouteKind.DIRECT, opened.route)
            var rounds = 0
            LiveSession(opened.channel, LiveMode.TEXT, android, windows, false, andStore, pause = { ++rounds < 3 }).run()
            server.join(10_000)
            assertEquals(listOf("only text"), winStore.received.map { Wire.textOf(it.first.data) })
            assertTrue(andStore.outgoing.isEmpty())
        }
    }

    @Test fun relayRejectsWrongKey() {
        val bad = Relay.Target("127.0.0.1", relayPort, newSecretHex())
        val s = Relay.dial(bad, Relay.Role.CONNECT, Relay.inviteRoom(newSecretHex()), 5_000)
        assertEquals(Relay.Wait.DENIED, Relay.await(s, 5_000))
        s.close()
    }

    @Test fun syncRejectsUnpairedCertificate() {
        ServerSocket(0, 1, java.net.InetAddress.getLoopbackAddress()).use { listener ->
            val stranger = TestSupport.credential("stranger")
            val t = thread { try { listener.accept().use { PinnedTls.server(it, windowsCred, android.pin, 5_000) } } catch (_: Exception) {} }
            val strangerId = DeviceIdentity(newWireId(), stranger.pin)
            assertFailsWith<Exception> { Connector(stranger, strangerId, windows).open(PeerRoute(null, "127.0.0.1", listener.localPort), 5_000) }
            t.join(5_000)
        }
    }
}
