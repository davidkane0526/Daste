// Daste Android clipboard helper. GPL-3.0, see the repository LICENSE.
package daste.clip;

/** The system clipboard as the server sees it, so the protocol can be tested without a phone. */
interface ClipboardPort {
    final class Clip {
        final String text;      // null when there is nothing Daste can sync
        final boolean sensitive;
        final String reason;    // why text is null, never clipboard content; null for OWN

        /** The PC's own text, still there. */
        static final Clip OWN = new Clip(null, false, null);

        Clip(String text, boolean sensitive, String reason) {
            this.text = text;
            this.sensitive = sensitive;
            this.reason = reason;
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
