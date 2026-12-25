#include "speak_control.hh"

#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <sys/stat.h>
#include <cstdio>

#include <chrono>

#include "alarm_scheduler.hh"
#include "app_paths.hh"
#include "intent_bridge.hh"
#include "ring_service.hh"

#define LOG_TAG "SpeakControl"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

std::string speakVoiceDir(const sc::SpeakSettings& s) {
    return s.voiceDir.empty() ? std::string("/storage/emulated/0/simpleClock/voice") : s.voiceDir;
}

std::string bundledVoiceDir(const std::string& stateDir) {
    return stateDir + (stateDir.empty() || stateDir.back() == '/' ? "" : "/") + "voice_bundled";
}

void prepareBundledClips(void* nativeApp, const std::string& stateDir) {
    auto* app = static_cast<android_app*>(nativeApp);
    if (!app || !app->activity || !app->activity->assetManager) return;
    AAssetManager* am = app->activity->assetManager;
    AAssetDir* d = AAssetManager_openDir(am, "voice");
    if (!d) return;   // no clips shipped in this build: the user folder still works
    const std::string out = bundledVoiceDir(stateDir);
    ::mkdir(out.c_str(), 0755);
    int copied = 0;
    while (const char* name = AAssetDir_getNextFileName(d)) {
        AAsset* a = AAssetManager_open(am, (std::string("voice/") + name).c_str(),
                                       AASSET_MODE_STREAMING);
        if (!a) continue;
        const std::string dst = out + "/" + name;
        struct stat st;
        if (::stat(dst.c_str(), &st) == 0 && (off_t)AAsset_getLength64(a) == st.st_size) {
            AAsset_close(a);
            continue;
        }
        const std::string tmp = dst + ".tmp";   // atomic: a half file would break the ring of clips
        FILE* f = std::fopen(tmp.c_str(), "wb");
        bool ok = f != nullptr;
        char buf[16384];
        int n;
        while (ok && (n = AAsset_read(a, buf, sizeof buf)) > 0)
            ok = std::fwrite(buf, 1, (size_t)n, f) == (size_t)n;
        if (f) ok = (std::fclose(f) == 0) && ok;
        AAsset_close(a);
        if (ok && std::rename(tmp.c_str(), dst.c_str()) == 0) ++copied;
        else { std::remove(tmp.c_str()); LOGI("could not unpack %s", name); }
    }
    AAssetDir_close(d);
    if (copied) LOGI("unpacked %d bundled clips", copied);
}

void applySpeak(void* nativeApp, const sc::SpeakSettings& s) {
    AlarmScheduler sched(nativeApp);
    IntentBridge bridge(nativeApp);
    if (s.enabled) prepareBundledClips(nativeApp, app_paths::stateDir());
    if (!s.enabled) {
        sched.cancelSpeak();
        if (!ring_service::active()) bridge.stopAlarmService();
        LOGI("speak off");
        return;
    }
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const int64_t at = sc::nextSpeakMs(s, now, sc::posixTimeConv());
    if (at >= 0) sched.scheduleSpeak(at);
    if (!ring_service::active()) bridge.startSpeakService();
    LOGI("speak on, next slot %lld", (long long)at);
}

void requestBatteryExemption(void* nativeApp) {
    IntentBridge(nativeApp).requestIgnoreBatteryOptimizations();
}
