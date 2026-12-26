// Daste Android clipboard helper tests. GPL-3.0, see the repository LICENSE.
package daste.clip;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;

/**
 * The real protocol code with an in-memory clipboard on a loopback TCP port,
 * so tests run on a PC. It proves nothing about Android's clipboard.
 * Commands on stdin: "copy HEX", "secret HEX", "image", "drop",
 * "again" (a second event for the same copy).
 */
public final class FakeHelper implements ClipServer.Control, ClipboardPort {
    private Listener listener;
    private String text;
    private boolean sensitive;
    private boolean image;
    private long time;
    private volatile Socket client;

    public static void main(String[] args) throws Exception {
        new FakeHelper().run(hex(args[0]), args.length > 1 && args[1].equals("catchup"));
    }

    static byte[] hex(String s) {
        byte[] out = new byte[s.length() / 2];
        for (int i = 0; i < out.length; ++i) {
            out[i] = (byte) Integer.parseInt(s.substring(2 * i, 2 * i + 2), 16);
        }
        return out;
    }

    private void run(byte[] secret, boolean catchUp) throws Exception {
        final ClipServer server = new ClipServer(secret, this, this, catchUp);
        final ServerSocket listening = new ServerSocket(0, 4, InetAddress.getLoopbackAddress());
        System.out.println(listening.getLocalPort());
        System.out.flush();
        Thread accept = new Thread(new Runnable() {
            @Override
            public void run() {
                while (true) {
                    try {
                        final Socket socket = listening.accept();
                        socket.setSoTimeout(1000);
                        new Thread(new Runnable() {
                            @Override
                            public void run() {
                                try {
                                    server.serve(socket.getInputStream(), socket.getOutputStream(), socket, new Runnable() {
                                        @Override
                                        public void run() {
                                            client = socket;
                                            try {
                                                socket.setSoTimeout(45_000);
                                            } catch (java.io.IOException e) {
                                                throw new IllegalStateException(e);
                                            }
                                        }
                                    });
                                } catch (java.io.IOException e) {
                                    throw new IllegalStateException(e);
                                }
                            }
                        }).start();
                    } catch (java.io.IOException e) {
                        return;
                    }
                }
            }
        });
        accept.setDaemon(true);
        accept.start();
        BufferedReader in = new BufferedReader(new InputStreamReader(System.in, StandardCharsets.US_ASCII));
        String line;
        while ((line = in.readLine()) != null) {
            String[] words = line.split(" ");
            if (words[0].equals("again")) {
                listener.changed();
                continue;
            }
            if (words[0].equals("drop")) {
                client.close();
                continue;
            }
            synchronized (this) {
                image = words[0].equals("image");
                sensitive = words[0].equals("secret");
                time++;
                text = image ? null : new String(hex(words[1]), StandardCharsets.UTF_8);
            }
            listener.changed();
        }
        System.exit(0);
    }

    @Override
    public synchronized Clip read() {
        if (text != null) {
            return new Clip(text, sensitive, null, time);
        }
        return new Clip(null, false, image ? "not_text image/png" : "empty_or_denied", time);
    }

    @Override
    public synchronized int write(String value, boolean secret) {
        text = value;
        sensitive = secret;
        image = false;
        return Wire.SET_OK;
    }

    @Override
    public void listen(Listener target) {
        listener = target;
    }

    @Override
    public String info() {
        return "sdk=0\nmodel=fake\n";
    }

    @Override
    public void quit() {
        System.exit(0);
    }

    @Override
    public void armReenable() {
    }

    @Override
    public String reenableResult() {
        return "not_run";
    }
}
