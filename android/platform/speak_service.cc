// JNI entry points for speak-the-time (ADR-022), called by AlarmReceiver (the quarter
// fires) and AlarmService (play). All decisions are made here and in core; Java only
// reports OS facts (screen on, in a call) and owns the service lifecycle.
#include <android/log.h>
#include <jni.h>

#include <chrono>
#include <string>

#include "alarm_scheduler.hh"
#include "clock/speak.hh"
#include "ring_service.hh"
#include "ringer.hh"
#include "speak_control.hh"
#include "speaker.hh"

#define LOG_TAG "SpeakService"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

std::string utf(JNIEnv* e, jstring s) {
    if (!s) return {};
    const char* c = e->GetStringUTFChars(s, nullptr);
    std::string r = c ? c : "";
    if (c) e->ReleaseStringUTFChars(s, c);
    return r;
}
}  // namespace

extern "C" {

// A quarter-hour broadcast arrived. Re-arms the next slot FIRST (so a skip or a crash
// never ends the chain), then decides. Returns 0 = mode is off (do nothing),
// 1 = speak now, 2 = on but skip this slot (keep the service up, play nothing).
JNIEXPORT jint JNICALL Java_io_nava_simpleclock_AlarmReceiver_nativeSpeakSlot(
        JNIEnv* e, jclass, jobject ctx, jstring jdir, jboolean interactive, jboolean inCall) {
    const sc::SpeakSettings s = sc::loadSpeak(utf(e, jdir));
    AlarmScheduler sched(e, ctx);
    const sc::TimeConv tc = sc::posixTimeConv();
    const int64_t now = nowMs();
    if (!s.enabled) {
        sched.cancelSpeak();
        return 0;
    }
    const int64_t next = sc::nextSpeakMs(s, now, tc);
    if (next >= 0) sched.scheduleSpeak(next);
    const bool ringing = ring_service::active() || Ringer::shared().ringing();
    const bool speak = sc::shouldSpeak(s, tc.toLocal(now), interactive == JNI_TRUE,
                                       ringing, inCall == JNI_TRUE);
    LOGI("slot: interactive=%d ringing=%d inCall=%d -> %s; next=%lld", (int)interactive,
         (int)ringing, (int)inCall, speak ? "SPEAK" : "skip", (long long)next);
    return speak ? 1 : 2;
}

// AlarmService, speak mode "play": say the current quarter now (non-blocking).
JNIEXPORT void JNICALL Java_io_nava_simpleclock_AlarmService_nativeSpeak(
        JNIEnv* e, jclass, jobject, jstring jdir) {
    const sc::SpeakSettings s = sc::loadSpeak(utf(e, jdir));
    const sc::LocalTime t = sc::posixTimeConv().toLocal(nowMs());
    Speaker::shared().speak(speakVoiceDir(s), bundledVoiceDir(utf(e, jdir)),
                            sc::clipsFor(t.hour, t.minute));
}

}  // extern "C"
