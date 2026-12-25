#include <android_native_app_glue.h>
#include <android/log.h>

#include <exception>
#include <memory>

#include "android_host.hh"  // app_shell: the Android Host
#include "clock_view.hh"

#define LOG_TAG "ClockMain"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// The Android entry point: construct the app, hand it a Host, run it.
//
// Why it is loud: when android_main() returns the activity finishes, so every
// failure looks the same from outside (the app opens and closes). The phase lines
// are the only way to tell "create() refused" from "something threw" from "it ran
// and quit" (CLAUDE.md rule 8). Filter with:
//     adb logcat -s ClockMain:V AndroidHost:V simple_clock:V
void android_main(android_app* state) {
    LOGI("phase 1/5: entry -- constructing ClockView");
    try {
        ClockView win;

        LOGI("phase 2/5: create() -- host init, Vulkan, fonts");
        // "clock_fire" is the extra our alarm PendingIntent carries (ADR-003);
        // all-files access is never requested at startup (ADR-011).
        if (!win.create(std::make_unique<AndroidHost>(state, "clock_fire", "",
                                                      /*requestAllFilesAccess=*/false))) {
            LOGE("phase 2/5 FAILED: create() returned false -- the activity will now "
                 "finish. The line above this one is the reason.");
            return;
        }

        LOGI("phase 3/5: create() OK -- entering run()");
        win.run();

        LOGI("phase 4/5: run() returned -- shutting down");
        win.shutdown();
        LOGI("phase 5/5: clean exit");
    } catch (const std::exception& e) {
        LOGE("FATAL: unhandled exception: %s", e.what());
    } catch (...) {
        LOGE("FATAL: unhandled non-standard exception");
    }
}
