#pragma once
// The launch intent and the task, through JNI. Plain C++ header (CLAUDE.md rule 2).
#include <cstdint>
#include <optional>

class IntentBridge {
public:
    explicit IntentBridge(void* nativeApp);   // Host::nativeApp(), the android_app*

    // Reads the "clock_fire" extra from getIntent() and REMOVES it, so a rotation,
    // resume or focus change cannot fire the same alarm twice.
    std::optional<int64_t> takeFireExtra();
    // Activity.moveTaskToBack(true): back to the lock or home screen after a ring.
    void moveTaskToBack();

    // Activity.stopService(AlarmService): ends the ring service (and its notification)
    // when the activity dismisses or snoozes a ring (ADR-021). Harmless if not running.
    void stopAlarmService();
    // Android 13+: asks for POST_NOTIFICATIONS once if it is not granted. Without it the
    // full-screen intent is dropped (the sound still plays, the screen does not open).
    void requestNotificationPermission();

    // Speak-the-time (ADR-022): starts AlarmService in its "keep" mode, a foreground
    // service with a low-importance notification that keeps the process alive. The app
    // is in the foreground when this is called, so Android allows it.
    void startSpeakService();
    // ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS for this package (needs the manifest
    // permission; fine for a sideloaded app).
    void requestIgnoreBatteryOptimizations();

private:
    void* app_;
};
