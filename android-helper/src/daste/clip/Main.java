// Daste Android clipboard helper. GPL-3.0, see the repository LICENSE.
package daste.clip;

import android.net.Credentials;
import android.net.LocalServerSocket;
import android.net.LocalSocket;
import android.os.Looper;
import android.os.Process;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Started by Daste over adb, never installed:
 *   CLASSPATH=FOLDER/daste-clip.jar app_process /system/bin daste.clip.Main SOCKET FOLDER [catchup]
 * FOLDER belongs to one PC and holds "secret", which that PC wrote.
 * It listens on an abstract local socket, not on the network.
 */
public final class Main implements ClipServer.Control {
    private static final int ROOT_UID = 0;
    private static final int SHELL_UID = 2000;
    private static final int AUTH_TIMEOUT_MS = 5_000;
    private static final int READ_TIMEOUT_MS = 45_000; // the PC pings every 10 s
    private static final int MAX_CONNECTIONS = 4;
    private static final long MAX_IDLE_MS = 24L * 60 * 60 * 1000;
    private static final long REENABLE_WINDOW_MS = 5L * 60 * 1000;

    private final File folder;
    private volatile String reenable = "not_run";

    private Main(File folder) {
        this.folder = folder;
    }

    /** Never pass clipboard text or an exception message that may contain it. */
    static void log(String what, Throwable error) {
        System.err.println("daste-clip: " + what + (error == null ? "" : ": " + error.getClass().getName()));
    }

    /**
     * For start-up only, when no clipboard has been read: says enough to fix a
     * phone nobody here has. Daste shows it in its diagnostics.
     */
    static void explain(String what, Throwable error) {
        StringBuilder out = new StringBuilder("daste-clip: " + what);
        Throwable at = error;
        for (int depth = 0; at != null && depth < 4; ++depth, at = at.getCause()) {
            out.append(depth == 0 ? ": " : "\n  cause: ").append(at.getClass().getName());
            String message = at.getMessage();
            if (message != null) {
                out.append(": ").append(message.substring(0, Math.min(message.length(), 160)).replace('\n', ' '));
            }
            StackTraceElement[] trace = at.getStackTrace();
            for (int i = 0; i < Math.min(trace.length, 3); ++i) {
                out.append("\n  at ").append(trace[i].getClassName()).append('.').append(trace[i].getMethodName());
            }
        }
        System.err.println(out);
    }

    public static void main(String[] args) {
        boolean started = false;
        try {
            if (Process.myUid() == ROOT_UID) {
                // The clipboard service refuses root under the shell's package name.
                android.system.Os.setgid(SHELL_UID);
                android.system.Os.setuid(SHELL_UID);
            }
            if (args.length < 2 || !args[0].matches("daste-clip-[0-9a-f]{16}")
                    || !args[1].matches("/data/local/tmp/daste(-[0-9a-f]{8})?")) {
                throw new IllegalArgumentException("arguments");
            }
            new Main(new File(args[1])).run(args[0], args.length > 2 && args[2].equals("catchup"));
            started = true;
            Looper.loop();
        } catch (Throwable e) {
            if (started) {
                log("fatal", e);
            } else {
                explain("fatal", e);
            }
            System.exit(1);
        }
    }

    private void run(String name, boolean catchUp) throws Exception {
        byte[] secret = readSecret();
        log("secret read", null);
        ShellContext context = ShellContext.create();
        final ClipServer server = new ClipServer(secret, new AndroidClipboard(context), this, catchUp);
        log("clipboard found", null);
        final LocalServerSocket listening = new LocalServerSocket(name);
        writePid();
        log("ready", null);
        daemon("daste-accept", new Runnable() {
            @Override
            public void run() {
                accept(listening, server);
            }
        });
        daemon("daste-idle", new Runnable() {
            @Override
            public void run() {
                while (server.idleMs() < MAX_IDLE_MS) {
                    sleep(10 * 60 * 1000);
                }
                quit();
            }
        });
    }

    private static void daemon(String name, Runnable task) {
        Thread thread = new Thread(task, name);
        thread.setDaemon(true);
        thread.start();
    }

    private void accept(LocalServerSocket listening, final ClipServer server) {
        final AtomicInteger open = new AtomicInteger();
        while (true) {
            try {
                final LocalSocket socket = listening.accept();
                Credentials peer = socket.getPeerCredentials();
                // Through adb the peer is adbd, which runs as shell (or root on test builds).
                if ((peer.getUid() != SHELL_UID && peer.getUid() != ROOT_UID) || open.get() >= MAX_CONNECTIONS) {
                    log("refused a connection from uid " + peer.getUid(), null);
                    socket.close();
                    continue;
                }
                open.incrementAndGet();
                daemon("daste-client", new Runnable() {
                    @Override
                    public void run() {
                        try {
                            serve(socket, server);
                        } finally {
                            open.decrementAndGet();
                        }
                    }
                });
            } catch (IOException e) {
                log("accept", e);
                sleep(1000);
            }
        }
    }

    private static void serve(final LocalSocket socket, ClipServer server) {
        try {
            socket.setSoTimeout(AUTH_TIMEOUT_MS);
            final InputStream raw = socket.getInputStream();
            // LocalSocket.close() does not wake a blocked read; shutdown does.
            server.serve(raw, socket.getOutputStream(), new java.io.Closeable() {
                @Override
                public void close() throws IOException {
                    try {
                        socket.shutdownInput();
                        socket.shutdownOutput();
                    } catch (IOException e) {
                        // not connected any more
                    }
                    socket.close();
                }
            }, new Runnable() {
                @Override
                public void run() {
                    try {
                        socket.setSoTimeout(READ_TIMEOUT_MS);
                    } catch (IOException e) {
                        log("timeout", e);
                    }
                }
            });
        } catch (IOException e) {
            log("client", e);
        }
    }

    private byte[] readSecret() throws IOException {
        byte[] text = new byte[64];
        try (FileInputStream in = new FileInputStream(new File(folder, "secret"))) {
            int at = 0;
            while (at < text.length) {
                int n = in.read(text, at, text.length - at);
                if (n < 0) {
                    throw new IOException("short secret");
                }
                at += n;
            }
        }
        byte[] secret = new byte[32];
        for (int i = 0; i < secret.length; ++i) {
            int high = Character.digit(text[2 * i], 16);
            int low = Character.digit(text[2 * i + 1], 16);
            if (high < 0 || low < 0) {
                throw new IOException("bad secret");
            }
            secret[i] = (byte) (high << 4 | low);
        }
        return secret;
    }

    private void writePid() throws IOException {
        try (FileOutputStream out = new FileOutputStream(new File(folder, "pid"))) {
            out.write(Integer.toString(Process.myPid()).getBytes(StandardCharsets.US_ASCII));
        }
    }

    @Override
    public void quit() {
        log("quit", null);
        System.exit(0);
    }

    /**
     * One-shot test, started only by the PC's "reenable" command: wait until
     * the user switches wireless debugging off, switch it on again, and check
     * by reading it back, because some vendors accept the write and drop it.
     */
    @Override
    public synchronized void armReenable() {
        if ("waiting".equals(reenable)) {
            return;
        }
        reenable = "waiting";
        daemon("daste-reenable", new Runnable() {
            @Override
            public void run() {
                long end = System.currentTimeMillis() + REENABLE_WINDOW_MS;
                String result = "switch_not_turned_off";
                while (System.currentTimeMillis() < end) {
                    if ("0".equals(settings("get", null))) {
                        sleep(3000);
                        settings("put", "1");
                        sleep(3000);
                        result = "1".equals(settings("get", null)) ? "worked" : "refused";
                        break;
                    }
                    sleep(1000);
                }
                reenable = result;
            }
        });
    }

    @Override
    public String reenableResult() {
        return reenable;
    }

    private static String settings(String verb, String value) {
        try {
            ProcessBuilder builder = value == null
                    ? new ProcessBuilder("/system/bin/settings", verb, "global", "adb_wifi_enabled")
                    : new ProcessBuilder("/system/bin/settings", verb, "global", "adb_wifi_enabled", value);
            java.lang.Process process = builder.redirectErrorStream(true).start();
            process.getOutputStream().close();
            String line;
            try (BufferedReader reader = new BufferedReader(
                    new InputStreamReader(process.getInputStream(), StandardCharsets.US_ASCII))) {
                line = reader.readLine();
            }
            process.waitFor();
            return line == null ? "" : line.trim();
        } catch (IOException | InterruptedException e) {
            log("settings", e);
            return "";
        }
    }

    private static void sleep(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }
}
