// Daste Android clipboard helper. GPL-3.0, see the repository LICENSE.
package daste.clip;

import java.io.Closeable;
import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.CharBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.SecureRandom;
import java.util.Arrays;
import java.util.concurrent.LinkedBlockingDeque;

/**
 * Serves one authenticated PC at a time. While no PC is connected it keeps no
 * clipboard text, only the fact that something changed; the current clip is
 * read again when the PC returns.
 */
final class ClipServer implements ClipboardPort.Listener {
    interface Control {
        void quit();

        void armReenable();

        String reenableResult();
    }

    private static final int MAX_QUEUE = 32;
    // A clip sent this shortly before a lost connection may not have arrived.
    // It is sent again after reconnecting; the PC drops an exact repeat.
    private static final long UNSURE_MS = 60_000;

    private final byte[] secret;
    private final ClipboardPort clipboard;
    private final Control control;
    private final SecureRandom random = new SecureRandom();

    private Session current;
    private boolean changedWhileAway;
    private long lastCopied;
    private long lastClipMs;
    private long lastSeenMs = System.currentTimeMillis();

    /** catchUp: this process replaces one that was killed, so a copy may have been missed. */
    ClipServer(byte[] secret, ClipboardPort clipboard, Control control, boolean catchUp) {
        this.secret = secret.clone();
        this.clipboard = clipboard;
        this.control = control;
        this.changedWhileAway = catchUp;
        clipboard.listen(this);
    }

    synchronized long idleMs() {
        return current != null ? 0 : System.currentTimeMillis() - lastSeenMs;
    }

    @Override
    public void changed() {
        Session session;
        synchronized (this) {
            session = current;
            if (session == null) {
                changedWhileAway = true;
                return;
            }
        }
        sendCurrentClip(session, 0);
    }

    private void sendCurrentClip(Session session, int flags) {
        ClipboardPort.Clip clip = clipboard.read();
        if (clip == ClipboardPort.Clip.OWN) {
            return;
        }
        synchronized (this) {
            // Android 12 and newer report one copy twice: again when they have classified the text.
            boolean repeat = clip.time != 0 && clip.time == lastCopied;
            lastCopied = clip.time;
            if (repeat && flags == 0) {
                return;
            }
        }
        if (clip.text == null) {
            session.queue(Wire.NOTE, ascii(clip.reason));
            return;
        }
        byte[] text = clip.text.getBytes(StandardCharsets.UTF_8);
        if (text.length > Wire.MAX_TEXT) {
            session.queue(Wire.NOTE, ascii("too_large"));
            return;
        }
        byte[] body = new byte[1 + text.length];
        body[0] = (byte) (flags | (clip.sensitive ? Wire.FLAG_SENSITIVE : 0));
        System.arraycopy(text, 0, body, 1, text.length);
        synchronized (this) {
            lastClipMs = System.currentTimeMillis();
        }
        session.queue(Wire.CLIP, body);
        synchronized (this) {
            // The session may have ended while this clip was being read.
            if (current == null) {
                changedWhileAway = true;
            }
        }
    }

    /**
     * Runs one connection to its end. The caller has set a short read timeout
     * for the handshake; authenticated is run once the PC has proved itself.
     */
    void serve(InputStream input, OutputStream output, Closeable connection, Runnable authenticated) {
        Session session = new Session(output, connection);
        try {
            DataInputStream in = new DataInputStream(input);
            byte[] ours = new byte[Wire.NONCE];
            random.nextBytes(ours);
            byte[] hello = new byte[1 + ours.length];
            hello[0] = Wire.VERSION;
            System.arraycopy(ours, 0, hello, 1, ours.length);
            Wire.write(session.out, Wire.HELLO, hello);

            Wire.Frame auth = Wire.read(in);
            if (auth.type != Wire.AUTH || auth.body.length != Wire.NONCE + Wire.MAC) {
                return;
            }
            byte[] theirs = Arrays.copyOfRange(auth.body, 0, Wire.NONCE);
            byte[] proof = Arrays.copyOfRange(auth.body, Wire.NONCE, auth.body.length);
            if (!Wire.same(proof, Wire.mac(secret, "daste-pc", ours, theirs))) {
                return;
            }
            authenticated.run();
            byte[] answer = Wire.mac(secret, "daste-phone", theirs, ours);
            byte[] info = status();
            byte[] ready = Arrays.copyOf(answer, answer.length + info.length);
            System.arraycopy(info, 0, ready, answer.length, info.length);
            Wire.write(session.out, Wire.READY, ready);

            session.start();
            boolean catchUp;
            Session old;
            synchronized (this) {
                old = current;
                current = session;
                catchUp = changedWhileAway;
                changedWhileAway = false;
            }
            if (old != null) {
                old.close();
            }
            if (catchUp) {
                sendCurrentClip(session, Wire.FLAG_CATCH_UP);
            }
            while (handle(session, Wire.read(in))) {
                // handled
            }
        } catch (IOException | GeneralSecurityException e) {
            // The connection ended; the accept loop is waiting for the next one.
        } finally {
            session.close();
            synchronized (this) {
                if (current == session) {
                    current = null;
                    lastSeenMs = System.currentTimeMillis();
                    if (lastClipMs != 0 && lastSeenMs - lastClipMs < UNSURE_MS) {
                        changedWhileAway = true;
                    }
                }
            }
        }
    }

    private boolean handle(Session session, Wire.Frame frame) {
        switch (frame.type) {
            case Wire.PING:
                session.queue(Wire.PONG, new byte[0]);
                return true;
            case Wire.STATUS:
                session.queue(Wire.STATUS, status());
                return true;
            case Wire.REENABLE:
                control.armReenable();
                return true;
            case Wire.QUIT:
                control.quit();
                return false;
            case Wire.SET:
                if (frame.body.length < 5) {
                    return false;
                }
                int result = set(frame.body);
                byte[] ack = Arrays.copyOf(frame.body, 5);
                ack[4] = (byte) result;
                session.queue(Wire.ACK, ack);
                return true;
            default:
                return false;
        }
    }

    private int set(byte[] body) {
        int length = body.length - 5;
        if (length < 1 || length > Wire.MAX_TEXT) {
            return Wire.SET_INVALID;
        }
        String text;
        try {
            CharBuffer chars = StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(body, 5, length));
            text = chars.toString();
        } catch (CharacterCodingException e) {
            return Wire.SET_INVALID;
        }
        return clipboard.write(text, (body[4] & Wire.FLAG_SENSITIVE) != 0);
    }

    private byte[] status() {
        return (clipboard.info() + "reenable=" + control.reenableResult() + "\n").getBytes(StandardCharsets.UTF_8);
    }

    private static byte[] ascii(String text) {
        return text.getBytes(StandardCharsets.US_ASCII);
    }

    /** Frames leave from one thread, so the clipboard callback never waits for the network. */
    private static final class Session implements Runnable {
        final DataOutputStream out;
        private final Closeable connection;
        private final LinkedBlockingDeque<Wire.Frame> frames = new LinkedBlockingDeque<>(MAX_QUEUE);
        private volatile boolean closed;
        private Thread writer;

        Session(OutputStream output, Closeable connection) {
            this.out = new DataOutputStream(new java.io.BufferedOutputStream(output));
            this.connection = connection;
        }

        void start() {
            writer = new Thread(this, "daste-writer");
            writer.setDaemon(true);
            writer.start();
        }

        void queue(int type, byte[] body) {
            // A PC that stops reading loses the connection, never single clips.
            if (!frames.offer(new Wire.Frame(type, body))) {
                close();
            }
        }

        @Override
        public void run() {
            try {
                while (!closed) {
                    Wire.Frame frame = frames.take();
                    Wire.write(out, frame.type, frame.body);
                }
            } catch (IOException | InterruptedException e) {
                close();
            }
        }

        void close() {
            closed = true;
            frames.clear();
            Thread thread = writer;
            if (thread != null && thread != Thread.currentThread()) {
                thread.interrupt();
            }
            try {
                connection.close();
            } catch (IOException e) {
                // already closed
            }
        }
    }
}
