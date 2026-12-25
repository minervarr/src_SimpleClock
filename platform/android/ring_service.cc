#include "ring_service.hh"

#include <android/log.h>
#include <jni.h>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <string>

#include "alarm_scheduler.hh"
#include "clock/schedule.hh"
#include "clock/state_io.hh"
#include "ringer.hh"
#include "speaker.hh"

#define LOG_TAG "RingService"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

struct Active {
    bool active = false;
    bool adopted = false;
    int64_t fireMs = -1;
    std::vector<int> ids;
};
std::mutex g_m;
Active g_ring;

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

// Arm the next OS alarm from the persisted state, like ClockView::reschedule().
void reschedule(JNIEnv* e, jobject ctx, const sc::State& st) {
    const sc::TimeConv tc = sc::posixTimeConv();
    AlarmScheduler sched(e, ctx);
    const sc::NextFire nf = sc::nextFire(st.alarms, st.snooze, nowMs(), tc);
    if (nf.atMs >= 0) {
        const bool ok = sched.schedule(nf.atMs);
        LOGI("next fire %lld%s", (long long)nf.atMs, ok ? "" : " REFUSED by the OS");
    } else {
        sched.cancel();
        LOGI("next fire none -- OS alarm cancelled");
    }
}

}  // namespace

namespace ring_service {
bool active() { std::lock_guard<std::mutex> g(g_m); return g_ring.active; }
std::vector<int> activeIds() { std::lock_guard<std::mutex> g(g_m); return g_ring.ids; }
int64_t activeFireMs() { std::lock_guard<std::mutex> g(g_m); return g_ring.fireMs; }
void adopt() { std::lock_guard<std::mutex> g(g_m); if (g_ring.active) g_ring.adopted = true; }
void clear() { std::lock_guard<std::mutex> g(g_m); g_ring = Active{}; }
}  // namespace ring_service

extern "C" {

// Called by AlarmService.onStartCommand on the Java main thread, after startForeground().
// Returns the ring timeout in ms (the service arms it), or -1 when nothing rings.
JNIEXPORT jlong JNICALL Java_io_nava_simpleclock_AlarmService_nativeFire(
        JNIEnv* e, jclass, jobject ctx, jstring jdir, jlong fireMs) {
    const std::string dir = utf(e, jdir);
    sc::State st = sc::loadState(dir);
    const sc::TimeConv tc = sc::posixTimeConv();
    const int64_t now = nowMs();
    if (now - fireMs > sc::kRingTimeoutMs) {
        LOGE("fire %lld is stale -- not ringing", (long long)fireMs);
        reschedule(e, ctx, st);
        return -1;
    }
    const std::vector<int> due = sc::dueForFire(st.alarms, st.snooze, fireMs, tc);
    if (due.empty()) {
        LOGE("fire %lld matches no alarm -- not ringing", (long long)fireMs);
        reschedule(e, ctx, st);
        return -1;
    }
    std::string sound;
    for (int id : due)
        if (const sc::Alarm* a = st.alarms.find(id)) { sound = a->sound; break; }
    bool already;
    {
        std::lock_guard<std::mutex> g(g_m);
        already = g_ring.active;
        if (!already) {
            g_ring.active = true;
            g_ring.adopted = false;
            g_ring.fireMs = fireMs;
            g_ring.ids.clear();
        }
        for (int id : due)
            if (std::find(g_ring.ids.begin(), g_ring.ids.end(), id) == g_ring.ids.end())
                g_ring.ids.push_back(id);
    }
    if (!already) Ringer::shared().start(sound);   // a second fire joins the running ring
    LOGI("RING (service) fire=%lld already=%d sound=%s", (long long)fireMs, already ? 1 : 0,
         sound.empty() ? "<tone>" : sound.c_str());
    // Arm the next alarm now so it is not lost if this ring is never answered.
    reschedule(e, ctx, st);
    return sc::kRingTimeoutMs;
}

// The service's timeout. If the activity has not taken the ring over, do what Dismiss
// does (afterRing, clear the snooze, save, re-arm) so repeating alarms keep working.
JNIEXPORT void JNICALL Java_io_nava_simpleclock_AlarmService_nativeTimeout(
        JNIEnv* e, jclass, jobject ctx, jstring jdir) {
    std::vector<int> ids;
    {
        std::lock_guard<std::mutex> g(g_m);
        if (!g_ring.active || g_ring.adopted) return;
        ids = g_ring.ids;
        g_ring = Active{};
    }
    Ringer::shared().stop();
    const std::string dir = utf(e, jdir);
    sc::State st = sc::loadState(dir);
    sc::afterRing(st.alarms, ids);
    st.snooze = sc::Snooze{};
    sc::saveAlarms(dir, st.alarms);
    sc::saveSnooze(dir, st.snooze);
    LOGI("ring timed out in the service -- dismissed");
    reschedule(e, ctx, st);
}

// AlarmService.onDestroy: the sound ends with the service.
JNIEXPORT void JNICALL Java_io_nava_simpleclock_AlarmService_nativeStop(JNIEnv*, jclass) {
    Ringer::shared().stop();
    Speaker::shared().stop();   // ADR-022: a speech never outlives the service
}

}  // extern "C"
