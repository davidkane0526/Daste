// Daste Android clipboard helper tests. GPL-3.0, see the repository LICENSE.
package daste.clip;

import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Context;
import android.net.Uri;
import android.os.PersistableBundle;

import java.nio.charset.StandardCharsets;

/**
 * Stands in for another program on the emulator, in a process of its own:
 * "copy HEX", "sensitive HEX" and "image" set the clipboard, "read" prints it.
 */
public final class OtherProgram {
    public static void main(String[] args) throws Exception {
        Context context = ShellContext.create();
        ClipboardManager manager = (ClipboardManager) context.getSystemService(Context.CLIPBOARD_SERVICE);
        if (args[0].equals("read")) {
            ClipData clip = manager.getPrimaryClip();
            CharSequence text = clip == null ? null : clip.getItemAt(0).getText();
            StringBuilder out = new StringBuilder("clip:");
            if (text != null) {
                for (byte b : text.toString().getBytes(StandardCharsets.UTF_8)) {
                    out.append(String.format("%02x", b));
                }
            }
            System.out.println(out);
        } else if (args[0].equals("image")) {
            manager.setPrimaryClip(new ClipData(new ClipDescription("test", new String[] {"image/png"}),
                    new ClipData.Item(Uri.parse("content://daste.test/1.png"))));
        } else {
            byte[] raw = new byte[args[1].length() / 2];
            for (int i = 0; i < raw.length; ++i) {
                raw[i] = (byte) Integer.parseInt(args[1].substring(2 * i, 2 * i + 2), 16);
            }
            ClipData clip = ClipData.newPlainText("test", new String(raw, StandardCharsets.UTF_8));
            if (args[0].equals("sensitive")) {
                PersistableBundle extras = new PersistableBundle();
                extras.putBoolean("android.content.extra.IS_SENSITIVE", true);
                clip.getDescription().setExtras(extras);
            }
            manager.setPrimaryClip(clip);
        }
        System.out.flush();
        System.exit(0);
    }
}
