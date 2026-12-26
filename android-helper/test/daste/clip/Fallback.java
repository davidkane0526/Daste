// Daste Android clipboard helper tests. GPL-3.0, see the repository LICENSE.
package daste.clip;

import android.content.Context;
import android.os.Looper;

import java.lang.reflect.Constructor;

/** The helper's clipboard without a system context, as on a phone where that cannot be made. */
public final class Fallback {
    public static void main(String[] args) throws Exception {
        Looper.prepareMainLooper();
        Constructor<ShellContext> made = ShellContext.class.getDeclaredConstructor(Context.class);
        made.setAccessible(true);
        AndroidClipboard clipboard = new AndroidClipboard(made.newInstance((Object) null));
        clipboard.listen(new ClipboardPort.Listener() {
            @Override
            public void changed() {
                // only registering is tested
            }
        });
        int stored = clipboard.write("fallback", false);
        boolean own = clipboard.read() == ClipboardPort.Clip.OWN;
        String listening = clipboard.info().replaceAll("(?s).*listening=(\\w+).*", "$1");
        System.out.println("fallback listening=" + listening + " stored=" + stored + " own=" + own);
        System.out.flush();
        System.exit(0);
    }
}
