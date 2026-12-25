package io.nava.simpleclock;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;

/**
 * The ring service (DECISIONS ADR-021). It exists only while an alarm rings.
 *
 *  - startForeground() with a full-screen-intent notification: the supported way to put
 *    the alarm screen over the keyguard from the background. When the phone is unlocked
 *    Android shows it as a heads-up instead, which is why the SERVICE (not the
 *    activity) starts the sound: it is never silent.
 *  - The sound, the persistence and the re-arming are C++ (nativeFire/nativeTimeout in
 *    platform/android/ring_service.cc); this class only owns Android lifecycle.
 *  - Same process as the activity, so the native Ringer and the ring state are shared.
 */
public class AlarmService extends Service {
    static { System.loadLibrary("simple_clock"); }

    static final String EXTRA_FIRE = "clock_fire";   // app-owned key, same as IntentBridge
    static final String EXTRA_SPEAK = "clock_speak"; // ADR-022: "keep" (stay up) or "play"
    private static final String SPEAK_CHANNEL = "speak_time";
    private boolean ringMode = false;   // a ring owns the notification; speak must not replace it
    private static final String CHANNEL = "alarm_ring";
    private static final int NOTIFICATION_ID = 1;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private PowerManager.WakeLock wakeLock;
    private Runnable timeout;

    private static native long nativeFire(Context ctx, String stateDir, long fireMs);
    private static native void nativeTimeout(Context ctx, String stateDir);
    private static native void nativeStop();
    private static native void nativeSpeak(Context ctx, String stateDir);

    @Override
    public IBinder onBind(Intent intent) { return null; }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        String speak = intent != null ? intent.getStringExtra(EXTRA_SPEAK) : null;
        if (speak != null) return onSpeak(speak);
        String fire = intent != null ? intent.getStringExtra(EXTRA_FIRE) : null;
        ringMode = true;
        startForegroundWithNotification(fire);

        if (wakeLock == null) {
            PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
            wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "simpleclock:ring");
            wakeLock.acquire(11 * 60 * 1000L);   // a little past the 10 min ring timeout
        }

        long fireMs;
        try { fireMs = Long.parseLong(fire); } catch (Exception e) { fireMs = -1; }
        final String dir = getFilesDir().getAbsolutePath() + "/";
        long timeoutMs = fireMs < 0 ? -1 : nativeFire(this, dir, fireMs);
        if (timeoutMs < 0) {
            stopSelf();
            return START_NOT_STICKY;
        }
        if (timeout != null) handler.removeCallbacks(timeout);
        timeout = () -> {
            nativeTimeout(this, dir);
            stopSelf();
        };
        handler.postDelayed(timeout, timeoutMs);
        return START_NOT_STICKY;
    }

    /** Speak-the-time (ADR-022): stay up as a foreground service, and play on "play". */
    private int onSpeak(String mode) {
        if (!ringMode) {
            NotificationManager nm = getSystemService(NotificationManager.class);
            // LOW: no sound, no heads-up; it only has to exist so Android keeps the
            // process alive despite background limits.
            nm.createNotificationChannel(new NotificationChannel(SPEAK_CHANNEL,
                    "Speak the time", NotificationManager.IMPORTANCE_LOW));
            Intent open = new Intent(this, MainActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
            PendingIntent pi = PendingIntent.getActivity(this, 4, open,
                    PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
            Notification n = new Notification.Builder(this, SPEAK_CHANNEL)
                    .setSmallIcon(android.R.drawable.ic_lock_idle_alarm)
                    .setContentTitle("Speaking the time")
                    .setContentText("Every 15 minutes while the screen is off")
                    .setOngoing(true)
                    .setContentIntent(pi)
                    .build();
            if (Build.VERSION.SDK_INT >= 29) {
                startForeground(NOTIFICATION_ID + 1, n,
                        ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
            } else {
                startForeground(NOTIFICATION_ID + 1, n);
            }
        }
        if ("play".equals(mode) && !ringMode) {
            PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
            PowerManager.WakeLock wl = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,
                    "simpleclock:speak");
            wl.acquire(30 * 1000L);   // a sentence is a few seconds; released by timeout
            nativeSpeak(this, getFilesDir().getAbsolutePath() + "/");
        }
        return START_NOT_STICKY;
    }

    private void startForegroundWithNotification(String fire) {
        NotificationManager nm = getSystemService(NotificationManager.class);
        // IMPORTANCE_HIGH is what allows the full-screen intent. No sound or vibration
        // on the channel: the native ring thread plays the sound on the alarm stream.
        NotificationChannel ch = new NotificationChannel(CHANNEL, "Alarm",
                NotificationManager.IMPORTANCE_HIGH);
        ch.setSound(null, null);
        ch.enableVibration(false);
        ch.setBypassDnd(true);
        nm.createNotificationChannel(ch);

        Intent open = new Intent(this, MainActivity.class)
                .setAction("io.nava.simpleclock.RING")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        if (fire != null) open.putExtra(EXTRA_FIRE, fire);
        PendingIntent pi = PendingIntent.getActivity(this, 2, open,
                PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);

        Notification n = new Notification.Builder(this, CHANNEL)
                .setSmallIcon(android.R.drawable.ic_lock_idle_alarm)
                .setContentTitle("Alarm")
                .setContentText("Tap to dismiss or snooze")
                .setCategory(Notification.CATEGORY_ALARM)
                .setOngoing(true)
                .setContentIntent(pi)
                .setFullScreenIntent(pi, true)
                .build();
        if (Build.VERSION.SDK_INT >= 29) {
            startForeground(NOTIFICATION_ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
        } else {
            startForeground(NOTIFICATION_ID, n);
        }
    }

    @Override
    public void onDestroy() {
        if (timeout != null) handler.removeCallbacks(timeout);
        nativeStop();
        if (wakeLock != null && wakeLock.isHeld()) wakeLock.release();
        super.onDestroy();
    }
}
