// Daste Android clipboard helper tests. GPL-3.0, see the repository LICENSE.
package daste.clip;

import java.lang.reflect.Method;

/**
 * Does on an emulator, as root, what a person does in Settings: "allow BSSID SSID"
 * trusts the current Wi-Fi for wireless debugging, "pair NAME PASSWORD" opens
 * pairing as if a QR code with these values had been scanned.
 */
public final class Wireless {
    public static void main(String[] args) throws Exception {
        Object binder = Class.forName("android.os.ServiceManager").getMethod("getService", String.class).invoke(null, "adb");
        Object adb = Class.forName("android.debug.IAdbManager$Stub")
                .getMethod("asInterface", Class.forName("android.os.IBinder")).invoke(null, binder);
        String wanted = args[0].equals("allow") ? "allowWirelessDebugging" : "enablePairingByQrCode";
        for (Method method : adb.getClass().getMethods()) {
            if (method.getName().equals(wanted)) {
                System.out.println(method);
                if (args[0].equals("allow")) {
                    // Android 17 also takes the network name.
                    if (method.getParameterCount() == 3) {
                        method.invoke(adb, true, args[1], args[2]);
                    } else {
                        method.invoke(adb, true, args[1]);
                    }
                } else {
                    method.invoke(adb, args[1], args[2]);
                }
                System.out.println("done");
            }
        }
        System.out.flush();
        System.exit(0);
    }
}
