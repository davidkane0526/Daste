// Daste Android clipboard helper. GPL-3.0, see the repository LICENSE.
package daste.clip;

import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;

import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;

/**
 * Frames between Daste and the helper: a big-endian u32 length (type and
 * payload), one type byte, then the payload. No clipboard content is sent
 * before both sides have proved that they hold the shared secret.
 */
final class Wire {
    static final int VERSION = 1;

    static final int HELLO = 1;     // phone: u8 version, 32-byte nonce
    static final int AUTH = 2;      // PC: 32-byte nonce, HMAC("daste-pc", phone nonce, PC nonce)
    static final int READY = 3;     // phone: HMAC("daste-phone", PC nonce, phone nonce), info lines
    static final int CLIP = 4;      // phone: u8 flags, UTF-8 text
    static final int SET = 5;       // PC: u32 sequence, u8 flags, UTF-8 text
    static final int ACK = 6;       // phone: u32 sequence, u8 result
    static final int PING = 7;      // PC
    static final int PONG = 8;      // phone
    static final int QUIT = 9;      // PC: stop the helper
    static final int NOTE = 10;     // phone: a reason without any clipboard content
    static final int REENABLE = 11; // PC: arm the one-shot wireless debugging test
    static final int STATUS = 12;   // PC asks (empty); phone answers with info lines

    static final int FLAG_SENSITIVE = 1;
    static final int FLAG_CATCH_UP = 2; // read after a reconnect, maybe already known to the PC

    static final int SET_OK = 0;
    static final int SET_REFUSED = 1;    // the system threw
    static final int SET_NOT_STORED = 2; // no error, but reading back gives something else
    static final int SET_INVALID = 3;

    static final int MAX_TEXT = 64 * 1024;
    static final int MAX_FRAME = MAX_TEXT + 64;
    static final int NONCE = 32;
    static final int MAC = 32;

    private Wire() {
    }

    static final class Frame {
        final int type;
        final byte[] body;

        Frame(int type, byte[] body) {
            this.type = type;
            this.body = body;
        }
    }

    static Frame read(DataInputStream in) throws IOException {
        int length = in.readInt();
        if (length < 1 || length > MAX_FRAME) {
            throw new IOException("bad frame length");
        }
        int type = in.readUnsignedByte();
        byte[] body = new byte[length - 1];
        in.readFully(body);
        return new Frame(type, body);
    }

    static void write(DataOutputStream out, int type, byte[] body) throws IOException {
        out.writeInt(body.length + 1);
        out.writeByte(type);
        out.write(body);
        out.flush();
    }

    static byte[] mac(byte[] secret, String role, byte[] first, byte[] second) throws GeneralSecurityException {
        Mac mac = Mac.getInstance("HmacSHA256");
        mac.init(new SecretKeySpec(secret, "HmacSHA256"));
        mac.update(role.getBytes(java.nio.charset.StandardCharsets.US_ASCII));
        mac.update(first);
        mac.update(second);
        return mac.doFinal();
    }

    static boolean same(byte[] a, byte[] b) {
        return MessageDigest.isEqual(a, b);
    }

    static int int32(byte[] b, int at) {
        return ((b[at] & 0xff) << 24) | ((b[at + 1] & 0xff) << 16) | ((b[at + 2] & 0xff) << 8) | (b[at + 3] & 0xff);
    }
}
