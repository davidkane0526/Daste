// Daste Android clipboard helper. GPL-3.0, see the repository LICENSE.
//
// Adapted from scrcpy (server/src/main/java/com/genymobile/scrcpy/FakeContext.java
// and Workarounds.java, commit ac19d5fc07d4fa6c14afd90c9f882952f7a5b59b).
// Copyright (C) 2018 Genymobile
// Copyright (C) 2018-2026 Romain Vimont
// Licensed under the Apache License, Version 2.0; see LICENSES/scrcpy-Apache-2.0.txt.
// Changes for Daste: reduced to what the clipboard service needs.
package daste.clip;

import android.app.Application;
import android.app.Instrumentation;
import android.content.AttributionSource;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.pm.ApplicationInfo;
import android.os.Build;
import android.os.Looper;
import android.os.Process;

import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;

/**
 * A context for a process started by app_process under the shell uid. System
 * services check that the package name belongs to the calling uid, and for the
 * shell uid that package is com.android.shell.
 */
final class ShellContext extends ContextWrapper {
    static final String PACKAGE = "com.android.shell";

    private ShellContext(Context base) {
        super(base);
    }

    /** Call once, on the thread that will run the main looper. */
    static ShellContext create() throws ReflectiveOperationException {
        Looper.prepareMainLooper();

        Class<?> threadClass = Class.forName("android.app.ActivityThread");
        Constructor<?> constructor = threadClass.getDeclaredConstructor();
        constructor.setAccessible(true);
        Object thread = constructor.newInstance();
        set(threadClass, null, "sCurrentActivityThread", thread);
        set(threadClass, thread, "mSystemThread", true);

        if (Build.VERSION.SDK_INT >= 31) {
            // Some Samsung builds need a configuration controller before the
            // system context exists (scrcpy issue 4467).
            try {
                Class<?> internal = Class.forName("android.app.ActivityThreadInternal");
                Constructor<?> c = Class.forName("android.app.ConfigurationController").getDeclaredConstructor(internal);
                c.setAccessible(true);
                set(threadClass, thread, "mConfigurationController", c.newInstance(thread));
            } catch (ReflectiveOperationException | RuntimeException e) {
                Main.log("configuration controller", e);
            }
        }

        Method getSystemContext = threadClass.getDeclaredMethod("getSystemContext");
        getSystemContext.setAccessible(true);
        ShellContext context = new ShellContext((Context) getSystemContext.invoke(thread));

        try {
            Class<?> dataClass = Class.forName("android.app.ActivityThread$AppBindData");
            Constructor<?> dataConstructor = dataClass.getDeclaredConstructor();
            dataConstructor.setAccessible(true);
            Object data = dataConstructor.newInstance();
            ApplicationInfo info = new ApplicationInfo();
            info.packageName = PACKAGE;
            set(dataClass, data, "appInfo", info);
            set(threadClass, thread, "mBoundApplication", data);
            Application application = Instrumentation.newApplication(Application.class, context);
            set(threadClass, thread, "mInitialApplication", application);
        } catch (ReflectiveOperationException | RuntimeException e) {
            // Only some vendor builds look at these.
            Main.log("application info", e);
        }
        return context;
    }

    private static void set(Class<?> type, Object target, String name, Object value) throws ReflectiveOperationException {
        Field field = type.getDeclaredField(name);
        field.setAccessible(true);
        field.set(target, value);
    }

    @Override
    public String getPackageName() {
        return PACKAGE;
    }

    @Override
    public String getOpPackageName() {
        return PACKAGE;
    }

    @Override
    public AttributionSource getAttributionSource() {
        return new AttributionSource.Builder(Process.myUid()).setPackageName(PACKAGE).build();
    }

    @Override
    public int getDeviceId() {
        return 0;
    }

    @Override
    public Context getApplicationContext() {
        return this;
    }

    @Override
    public Context createPackageContext(String packageName, int flags) {
        return this;
    }

    @Override
    public Object getSystemService(String name) {
        Object service = super.getSystemService(name);
        // The manager was built with the system context, whose package name is
        // "android". Samsung has a second clipboard service of its own
        // (scrcpy issues 6224 and 6523).
        if (service != null && (CLIPBOARD_SERVICE.equals(name) || "semclipboard".equals(name)
                || ACTIVITY_SERVICE.equals(name))) {
            try {
                set(service.getClass(), service, "mContext", this);
            } catch (ReflectiveOperationException e) {
                Main.log("service context", e);
            }
        }
        return service;
    }
}
