#pragma once
// AlarmManager.setAlarmClock through JNI (ADR-003). Exactly one OS alarm exists at a
// time; schedule() replaces it. Plain C++ header: no JNI types (CLAUDE.md rule 2).
// All calls on the glue thread.
#include <cstdint>
#include <memory>

class AlarmScheduler {
public:
    // nativeApp: Host::nativeApp(), the android_app*.
    explicit AlarmScheduler(void* nativeApp);
    // Service mode: jniEnv (JNIEnv*) and context (a jobject Context) are those of the
    // Java call we are inside; the scheduler must not outlive that call (ADR-021).
    AlarmScheduler(void* jniEnv, void* context);
    ~AlarmScheduler();

    // canScheduleExactAlarms() on API 31+; always true below 31.
    bool canScheduleExact();
    // Opens Settings' "Alarms & reminders" page for this app (API 31+).
    void openExactAlarmSettings();
    // Arms the single OS alarm at atMs (epoch ms), replacing any previous one.
    // False if the OS refused (SecurityException: exact alarms not permitted).
    bool schedule(int64_t atMs);
    void cancel();

    // The second OS alarm, for speak-the-time (ADR-022): setExactAndAllowWhileIdle, so
    // it shows no status-bar alarm icon and never replaces the real alarm above. The
    // broadcast (action SPEAK) goes to the same AlarmReceiver.
    bool scheduleSpeak(int64_t atMs);
    void cancelSpeak();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
