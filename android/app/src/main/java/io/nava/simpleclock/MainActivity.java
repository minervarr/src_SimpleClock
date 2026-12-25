package io.nava.simpleclock;

import android.content.Intent;
import io.nava.appshell.AppShellActivity;

/**
 * The app's only component (DECISIONS ADR-002).
 *
 * loadLibrary: NativeActivity dlopen()s the .so from native code, which never
 * registers it with the JVM — without this every native method of
 * AppShellActivity throws UnsatisfiedLinkError on the first frame.
 *
 * onNewIntent → setIntent: launchMode="singleTask" delivers the alarm's
 * PendingIntent to the RUNNING activity through onNewIntent; NativeActivity /
 * AppShellActivity don't store it, so getIntent() — which the native side reads —
 * would still return the launcher intent and the alarm would never ring.
 */
public class MainActivity extends AppShellActivity {
    static { System.loadLibrary("simple_clock"); }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
    }
}
