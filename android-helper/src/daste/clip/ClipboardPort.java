// Daste Android clipboard helper. GPL-3.0, see the repository LICENSE.
package daste.clip;

/** The system clipboard as the server sees it, so the protocol can be tested without a phone. */
interface ClipboardPort {
    final class Clip {
        final String text;      // null when there is nothing Daste can sync
        final boolean sensitive;
        final String reason;    // why text is null, never clipboard content; null for OWN

        final long time;        // when it was copied, 0 if unknown

        /** The PC's own text, still there. */
        static final Clip OWN = new Clip(null, false, null, 0);

        Clip(String text, boolean sensitive, String reason, long time) {
            this.text = text;
            this.sensitive = sensitive;
            this.reason = reason;
            this.time = time;
        }
    }

    interface Listener {
        /** The clipboard changed, perhaps by our own write. */
        void changed();
    }

    Clip read();

    /** Returns one of the Wire.SET_ results. */
    int write(String text, boolean sensitive);

    void listen(Listener listener);

    /** key=value lines about the phone and what worked so far. */
    String info();
}
