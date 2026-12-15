package daste.sync

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Golden bytes produced by compiling the Windows headers (DK/Sync/TextWire.h, ClipPayload.h, PairingInvite.h). */
class WireCompatibilityTest {
    private fun hex(s: String) = ByteArray(s.length / 2) { s.substring(it * 2, it * 2 + 2).toInt(16).toByte() }

    private val textCreate = "00000025000100040000001b0465762d31086f726967696e5f41046f626a39000000000000002a480069003dd800de0000"
    private val textAck = "0000001c0001000c0000001c0465762d31086f726967696e5f41046f626a39000000000000002a02"
    private val dcp1Png = "44435031000000010505000000000000000b89504e470d0a1a0a010203"
    private val payloadCreate = "000000340002000500000017026532086f726967696e5f41026f32000000000000000744435031000000010505000000000000000b89504e470d0a1a0a010203"

    @Test fun textCreateMatchesWindows() {
        val text = byteArrayOf('H'.code.toByte(), 0, 'i'.code.toByte(), 0, 0x3d, 0xd8.toByte(), 0x00, 0xde.toByte(), 0, 0)
        val encoded = Wire.encode(Wire.Message(true, "ev-1", "origin_A", "obj9", 42, text), Wire.Protocol.TEXT_V1)
        assertContentEquals(hex(textCreate), encoded)
        val decoded = assertNotNull(Wire.decode(hex(textCreate), Wire.Protocol.TEXT_V1))
        assertEquals("Hi😀", Wire.textOf(decoded.data))
        assertEquals(42, decoded.seq)
    }

    @Test fun ackMatchesWindows() {
        val ack = Wire.Message(false, "ev-1", "origin_A", "obj9", 42, stage = Wire.AckStage.APPLIED)
        assertContentEquals(hex(textAck), Wire.encode(ack, Wire.Protocol.TEXT_V1))
        val decoded = assertNotNull(Wire.decode(hex(textAck), Wire.Protocol.TEXT_V1))
        assertFalse(decoded.create)
        assertEquals(Wire.AckStage.APPLIED, decoded.stage)
        assertNull(Wire.decode(hex(textAck), Wire.Protocol.PAYLOAD_V2), "versions are never auto-detected")
    }

    @Test fun payloadMatchesWindows() {
        val png = hex("89504e470d0a1a0a010203")
        val env = assertNotNull(Clip.encode(Clip.png(png)))
        assertContentEquals(hex(dcp1Png), env)
        assertContentEquals(hex(payloadCreate), Wire.encode(Wire.Message(true, "e2", "origin_A", "o2", 7, env), Wire.Protocol.PAYLOAD_V2))
        val decoded = assertNotNull(Wire.decode(hex(payloadCreate), Wire.Protocol.PAYLOAD_V2))
        val payload = assertNotNull(Clip.decode(decoded.data))
        assertTrue(Clip.autoImage(payload))
        assertContentEquals(png, payload.find(Clip.Format.PNG)!!.bytes)
    }

    @Test fun rejectsMalformedInput() {
        val good = hex(textCreate)
        assertNull(Wire.decode(good.copyOf(good.size - 1), Wire.Protocol.TEXT_V1))
        val noNul = good.copyOf(); noNul[noNul.size - 1] = 1
        assertNull(Wire.decode(noNul, Wire.Protocol.TEXT_V1))
        assertNull(Wire.encode(Wire.Message(true, "bad id", "o", "x", 1, Wire.textBytes("x")!!), Wire.Protocol.TEXT_V1))
        assertNull(Wire.encode(Wire.Message(true, "e", "o", "x", 0, Wire.textBytes("x")!!), Wire.Protocol.TEXT_V1))
        assertNull(Wire.textBytes("a\u0000b"))
        assertFalse(Wire.validText(byteArrayOf(0x00, 0xdc.toByte(), 0, 0)), "lone low surrogate")
        assertNull(Clip.decode(hex(dcp1Png) + byteArrayOf(0)), "trailing bytes")
        val dup = Clip.Payload(listOf(Clip.Item(Clip.Format.PNG, Clip.Encoding.PNG, 0, byteArrayOf(1)), Clip.Item(Clip.Format.PNG, Clip.Encoding.PNG, 0, byteArrayOf(2))))
        assertNull(Clip.encode(dup))
        assertNull(Clip.encode(Clip.Payload(listOf(Clip.Item(Clip.Format.PNG, Clip.Encoding.DIB, 0, byteArrayOf(1))))))
    }

    @Test fun invitationsMatchWindows() {
        val now = 1999990000L
        val direct = "DASTE2|100.101.102.103|50300|2000000000|winpc01|${"a".repeat(64)}|${"b".repeat(64)}|1"
        val relay = "DASTE3|relay.example.com|7443|2000000000|winpc01|${"a".repeat(64)}|${"b".repeat(64)}|2|${"c".repeat(64)}"
        val d = assertNotNull(Invite.decode(direct, now))
        assertEquals(LiveMode.TEXT_AND_IMAGES, d.mode)
        assertEquals(50301, d.enrollmentPort)
        assertEquals(direct, d.encode())
        val r = assertNotNull(Invite.decode("  $relay\n", now))
        assertTrue(r.relay); assertEquals(7443, r.enrollmentPort); assertEquals(LiveMode.TEXT_IMAGES_RICH, r.mode)
        assertEquals(relay, r.encode())
        assertNull(Invite.decode(direct, 2000000001), "expired")
        assertNull(Invite.decode(direct.replace("100.101.102.103", "8.8.8.8"), now), "direct needs a private address")
        assertNull(Invite.decode(relay.replace("relay.example.com", "Relay.example.com"), now))
        assertNull(Invite.decode("$direct|${"c".repeat(64)}", now), "DASTE2 carries no key")
        assertNull(Invite.decode(relay.replace("|2|", "|3|"), now))
        assertNull(Invite.decode(relay.replace("c".repeat(64), "b".repeat(64)), now), "relay key equal to secret")
    }

    @Test fun relayRoomsAndMac() {
        // Values from daste_relay.py's definitions (SHA-256 / HMAC-SHA256 with the hex key as ASCII).
        assertEquals(sha256Hex("DASTE-RELAY-ROOM/1|invite|" + "b".repeat(64)), Relay.inviteRoom("b".repeat(64)))
        assertEquals(64, Relay.mac("0123456789abcdef".repeat(4), "f".repeat(64), Relay.Role.CONNECT, "e".repeat(64)).length)
    }
}
