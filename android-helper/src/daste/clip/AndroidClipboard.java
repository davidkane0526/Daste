// Daste Android clipboard helper. GPL-3.0, see the repository LICENSE.
package daste.clip;

import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.PersistableBundle;
import android.os.Process;

/** The real clipboard. Text only; other content is reported by its MIME type. */
final class AndroidClipboard implements ClipboardPort, ClipboardManager.OnPrimaryClipChangedListener {
    private static final String LABEL = "Daste";
    private static final String EXTRA_IS_SENSITIVE = "android.content.extra.IS_SENSITIVE"; // public since API 33

    private final Context context;
    private final ClipboardManager manager;

    private Listener listener;
    private String lastWritten;
    private long lastWrittenMs;
    private int events;
    private int ownEvents;
    private int emptyReads;
    private String lastError = "none";

    AndroidClipboard(Context context) {
        this.context = context;
        manager = (ClipboardManager) context.getSystemService(Context.CLIPBOARD_SERVICE);
        if (manager == null) {
            throw new IllegalStateException("no clipboard service");
        }
    }

    @Override
    public void listen(Listener listener) {
        synchronized (this) {
            this.listener = listener;
        }
        manager.addPrimaryClipChangedListener(this);
    }

    @Override
    public void onPrimaryClipChanged() {
        Listener target;
        synchronized (this) {
            ++events;
            target = listener;
        }
        if (isOwnClip()) {
            synchronized (this) {
                ++ownEvents;
            }
            return;
        }
        target.changed();
    }

    /** True when the clipboard still holds what write() put there. */
    private boolean isOwnClip() {
        String expected;
        long age;
        synchronized (this) {
            expected = lastWritten;
            age = System.currentTimeMillis() - lastWrittenMs;
        }
        ClipData clip = expected == null ? null : get();
        if (clip == null || clip.getItemCount() != 1
                || !expected.contentEquals(String.valueOf(clip.getItemAt(0).getText()))) {
            return false;
        }
        // The same words copied by hand later are a new clip. Some builds may
        // drop the label, so shortly after a write the text alone is enough.
        ClipDescription description = clip.getDescription();
        return age < 2000 || (description != null && LABEL.contentEquals(String.valueOf(description.getLabel())));
    }

    private ClipData get() {
        try {
            return manager.getPrimaryClip();
        } catch (RuntimeException e) {
            failed("read", e);
            return null;
        }
    }

    @Override
    public Clip read() {
        ClipData clip = get();
        if (clip == null || clip.getItemCount() == 0) {
            synchronized (this) {
                ++emptyReads;
            }
            // The system gives the same answer for "empty" and "not allowed".
            return new Clip(null, false, "empty_or_denied");
        }
        ClipDescription description = clip.getDescription();
        PersistableBundle extras = description == null ? null : description.getExtras();
        boolean sensitive = extras != null && extras.getBoolean(EXTRA_IS_SENSITIVE, false);
        CharSequence text = clip.getItemAt(0).getText();
        if (text == null || text.length() == 0) {
            String mime = description != null && description.getMimeTypeCount() > 0 ? description.getMimeType(0) : "";
            // The provider chose this string, so only a plain type name is passed on.
            boolean plain = mime != null && mime.matches("[a-z]{1,20}/[A-Za-z0-9.+*-]{1,60}");
            return new Clip(null, sensitive, "not_text " + (plain ? mime : "unknown"));
        }
        return new Clip(text.toString(), sensitive, null);
    }

    @Override
    public int write(String text, boolean sensitive) {
        ClipData clip = ClipData.newPlainText(LABEL, text);
        if (sensitive) {
            PersistableBundle extras = new PersistableBundle();
            extras.putBoolean(EXTRA_IS_SENSITIVE, true);
            clip.getDescription().setExtras(extras);
        }
        synchronized (this) {
            lastWritten = text;
            lastWrittenMs = System.currentTimeMillis();
        }
        try {
            manager.setPrimaryClip(clip);
        } catch (RuntimeException e) {
            failed("write", e);
            return Wire.SET_REFUSED;
        }
        return isOwnClip() ? Wire.SET_OK : Wire.SET_NOT_STORED;
    }

    private synchronized void failed(String what, RuntimeException e) {
        // The class name only: messages can quote what was being copied.
        lastError = what + ":" + e.getClass().getSimpleName();
    }

    private String granted(String permission) {
        try {
            int state = context.getPackageManager().checkPermission(permission, ShellContext.PACKAGE);
            return state == PackageManager.PERMISSION_GRANTED ? "yes" : "no";
        } catch (RuntimeException e) {
            return "unknown";
        }
    }

    @Override
    public synchronized String info() {
        return "sdk=" + Build.VERSION.SDK_INT + "\n"
                + "release=" + Build.VERSION.RELEASE + "\n"
                + "manufacturer=" + Build.MANUFACTURER + "\n"
                + "model=" + Build.MODEL + "\n"
                + "build=" + Build.DISPLAY + "\n"
                + "uid=" + Process.myUid() + "\n"
                + "pid=" + Process.myPid() + "\n"
                + "read_in_background=" + granted("android.permission.READ_CLIPBOARD_IN_BACKGROUND") + "\n"
                + "suppress_read_toast=" + granted("android.permission.SUPPRESS_CLIPBOARD_ACCESS_NOTIFICATION") + "\n"
                + "write_secure_settings=" + granted("android.permission.WRITE_SECURE_SETTINGS") + "\n"
                + "events=" + events + "\n"
                + "own_events=" + ownEvents + "\n"
                + "empty_reads=" + emptyReads + "\n"
                + "last_error=" + lastError + "\n";
    }
}
