package io.nava.simpleclock;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.media.AudioManager;
import android.os.PowerManager;

/**
 * Alarm fire entry point (DECISIONS ADR-021). AlarmManager.setAlarmClock delivers a
 * BROADCAST here even when the app is not running, and an alarm-clock broadcast may
 * start a foreground service from the background. Starting the activity directly is
 * refused by Android's background-launch rules (ADR-015), so the service does it
 * through a full-screen-intent notification. No logic here.
 *
 * Also receives the quarter-hour SPEAK broadcast (ADR-022): this class only reports two
 * OS facts (screen on, in a call) to C++, which decides.
 */
public class AlarmReceiver extends BroadcastReceiver {
    static { System.loadLibrary("simple_clock"); }

    static final String ACTION_SPEAK = "io.nava.simpleclock.SPEAK";

    private static native int nativeSpeakSlot(Context ctx, String stateDir,
                                              boolean interactive, boolean inCall);

    @Override
    public void onReceive(Context context, Intent intent) {
        if (ACTION_SPEAK.equals(intent.getAction())) {
            PowerManager pm = (PowerManager) context.getSystemService(Context.POWER_SERVICE);
            AudioManager am = (AudioManager) context.getSystemService(Context.AUDIO_SERVICE);
            boolean interactive = pm != null && pm.isInteractive();
            boolean inCall = am != null && am.getMode() != AudioManager.MODE_NORMAL;
            String dir = context.getFilesDir().getAbsolutePath() + "/";
            int r = nativeSpeakSlot(context, dir, interactive, inCall);
            if (r != 0) {
                Intent svc = new Intent(context, AlarmService.class);
                svc.putExtra(AlarmService.EXTRA_SPEAK, r == 1 ? "play" : "keep");
                context.startForegroundService(svc);
            }
            return;
        }
        Intent svc = new Intent(context, AlarmService.class);
        svc.putExtra(AlarmService.EXTRA_FIRE, intent.getStringExtra(AlarmService.EXTRA_FIRE));
        context.startForegroundService(svc);
    }
}
