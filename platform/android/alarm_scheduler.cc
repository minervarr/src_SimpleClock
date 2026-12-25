#include "alarm_scheduler.hh"

#include <android/api-level.h>
#include <android/log.h>

#include <string>

#include "jni_helpers.hh"

#define LOG_TAG "AlarmScheduler"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)

using vce::platform::jni::check_exc;
using vce::platform::jni::env_for;

namespace {
constexpr jint kFlagUpdateCurrent = 0x08000000;   // PendingIntent.FLAG_UPDATE_CURRENT
constexpr jint kFlagImmutable     = 0x04000000;   // PendingIntent.FLAG_IMMUTABLE
constexpr jint kFlagNoCreate      = 0x20000000;   // PendingIntent.FLAG_NO_CREATE
constexpr jint kOpRequestCode     = 0;
constexpr jint kShowRequestCode   = 1;
constexpr jint kSpeakRequestCode  = 3;   // 2 is the service's notification intent
// The action makes the operation intent distinct from the show intent, and it is
// what cancel() matches on (extras never take part in PendingIntent matching).
constexpr const char* kFireAction = "io.nava.simpleclock.FIRE";
constexpr const char* kSpeakAction = "io.nava.simpleclock.SPEAK";
constexpr const char* kFireExtra  = "clock_fire";   // app-owned key (CLAUDE.md rule 6)
}  // namespace

struct AlarmScheduler::Impl {
    android_app* app = nullptr;
    // Service mode (ADR-021): the ring service has no android_app, only the JNIEnv of
    // the Java call it is inside and its own Context. Valid only for that call.
    JNIEnv* fixedEnv = nullptr;
    jobject fixedCtx = nullptr;
    bool ready = false;
    jclass amCls = nullptr, infoCls = nullptr, piCls = nullptr, intentCls = nullptr,
           mainCls = nullptr, recvCls = nullptr;

    JNIEnv* env() { return fixedEnv ? fixedEnv : (app ? env_for(app) : nullptr); }
    jobject act() { return fixedCtx ? fixedCtx : app->activity->clazz; }

    bool init(JNIEnv* e) {
        if (ready) return true;
        auto load = [&](const char* n) { return jh::loadClassGlobal(e, act(), n); };
        amCls     = load("android.app.AlarmManager");
        infoCls   = load("android.app.AlarmManager$AlarmClockInfo");
        piCls     = load("android.app.PendingIntent");
        intentCls = load("android.content.Intent");
        mainCls   = load("io.nava.simpleclock.MainActivity");
        recvCls   = load("io.nava.simpleclock.AlarmReceiver");
        ready = amCls && infoCls && piCls && intentCls && mainCls && recvCls;
        if (!ready) LOGE("class lookup failed");
        return ready;
    }

    // Context.getSystemService("alarm") -> local ref, or nullptr.
    jobject alarmManager(JNIEnv* e) {
        jclass actCls = e->GetObjectClass(act());
        jmethodID gss = e->GetMethodID(actCls, "getSystemService",
                                       "(Ljava/lang/String;)Ljava/lang/Object;");
        check_exc(e, "getSystemService id");
        jstring name = jh::ascii(e, "alarm");
        jobject am = e->CallObjectMethod(act(), gss, name);
        if (check_exc(e, "getSystemService")) am = nullptr;
        e->DeleteLocalRef(name);
        e->DeleteLocalRef(actCls);
        return am;
    }

    // new Intent(ctx, cls) -> local ref.
    jobject classIntent(JNIEnv* e, jclass cls) {
        jmethodID ctor = e->GetMethodID(intentCls, "<init>",
                                        "(Landroid/content/Context;Ljava/lang/Class;)V");
        check_exc(e, "Intent ctor id");
        jobject i = e->NewObject(intentCls, ctor, act(), cls);
        if (check_exc(e, "new Intent")) return nullptr;
        return i;
    }

    jobject mainIntent(JNIEnv* e) { return classIntent(e, mainCls); }

    // The operation intent, a BROADCAST to AlarmReceiver (ADR-021): action FIRE, extra
    // clock_fire = atMs (when >= 0). An activity PendingIntent is refused by Android's
    // background-activity-launch rules (ADR-015); the receiver starts the ring service.
    jobject fireIntent(JNIEnv* e, int64_t atMs, const char* actionName = kFireAction) {
        jobject i = classIntent(e, recvCls);
        if (!i) return nullptr;
        jstring action = jh::ascii(e, actionName);
        jobject r = e->CallObjectMethod(i, e->GetMethodID(intentCls, "setAction",
                                        "(Ljava/lang/String;)Landroid/content/Intent;"), action);
        check_exc(e, "setAction");
        if (r) e->DeleteLocalRef(r);
        e->DeleteLocalRef(action);
        if (atMs >= 0) {
            jstring k = jh::ascii(e, kFireExtra);
            jstring v = jh::ascii(e, std::to_string((long long)atMs));
            r = e->CallObjectMethod(i, e->GetMethodID(intentCls, "putExtra",
                    "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;"), k, v);
            check_exc(e, "putExtra");
            if (r) e->DeleteLocalRef(r);
            e->DeleteLocalRef(k);
            e->DeleteLocalRef(v);
        }
        return i;
    }

    jobject pendingBroadcast(JNIEnv* e, jint requestCode, jobject intent, jint flags) {
        jmethodID gb = e->GetStaticMethodID(piCls, "getBroadcast",
            "(Landroid/content/Context;ILandroid/content/Intent;I)Landroid/app/PendingIntent;");
        check_exc(e, "getBroadcast id");
        jobject pi = e->CallStaticObjectMethod(piCls, gb, act(), requestCode, intent, flags);
        if (check_exc(e, "PendingIntent.getBroadcast")) return nullptr;
        return pi;
    }

    jobject pendingActivity(JNIEnv* e, jint requestCode, jobject intent, jint flags) {
        jmethodID ga = e->GetStaticMethodID(piCls, "getActivity",
            "(Landroid/content/Context;ILandroid/content/Intent;I)Landroid/app/PendingIntent;");
        check_exc(e, "getActivity id");
        jobject pi = e->CallStaticObjectMethod(piCls, ga, act(), requestCode, intent, flags);
        if (check_exc(e, "PendingIntent.getActivity")) return nullptr;
        return pi;
    }
};

AlarmScheduler::AlarmScheduler(void* nativeApp) : impl_(new Impl) {
    impl_->app = static_cast<android_app*>(nativeApp);
}

AlarmScheduler::AlarmScheduler(void* jniEnv, void* context) : impl_(new Impl) {
    impl_->fixedEnv = static_cast<JNIEnv*>(jniEnv);
    impl_->fixedCtx = static_cast<jobject>(context);
}

AlarmScheduler::~AlarmScheduler() {
    JNIEnv* e = impl_->env();
    if (!e) return;
    for (jclass c : {impl_->amCls, impl_->infoCls, impl_->piCls, impl_->intentCls, impl_->mainCls, impl_->recvCls})
        if (c) e->DeleteGlobalRef(c);
}

bool AlarmScheduler::canScheduleExact() {
    if (android_get_device_api_level() < 31) return true;
    JNIEnv* e = impl_->env();
    if (!e || !impl_->init(e)) return true;   // unknown: do not nag with a banner
    jobject am = impl_->alarmManager(e);
    if (!am) return true;
    jmethodID m = e->GetMethodID(impl_->amCls, "canScheduleExactAlarms", "()Z");
    bool ok = true;
    if (!check_exc(e, "canScheduleExactAlarms id")) {
        ok = e->CallBooleanMethod(am, m) == JNI_TRUE;
        if (check_exc(e, "canScheduleExactAlarms")) ok = true;
    }
    e->DeleteLocalRef(am);
    return ok;
}

void AlarmScheduler::openExactAlarmSettings() {
    if (android_get_device_api_level() < 31) return;
    JNIEnv* e = impl_->env();
    if (!e || !impl_->init(e)) return;
    jobject act = impl_->act();
    jclass actCls = e->GetObjectClass(act);
    jstring pkg = (jstring)e->CallObjectMethod(
        act, e->GetMethodID(actCls, "getPackageName", "()Ljava/lang/String;"));
    if (check_exc(e, "getPackageName") || !pkg) { e->DeleteLocalRef(actCls); return; }
    const char* p = e->GetStringUTFChars(pkg, nullptr);
    std::string uriStr = std::string("package:") + (p ? p : "");
    if (p) e->ReleaseStringUTFChars(pkg, p);

    jclass uriCls = e->FindClass("android/net/Uri");
    check_exc(e, "FindClass Uri");
    jstring us = jh::ascii(e, uriStr);
    jobject uri = e->CallStaticObjectMethod(uriCls,
        e->GetStaticMethodID(uriCls, "parse", "(Ljava/lang/String;)Landroid/net/Uri;"), us);
    check_exc(e, "Uri.parse");
    jstring action = jh::ascii(e, "android.settings.REQUEST_SCHEDULE_EXACT_ALARM");
    jobject intent = e->NewObject(impl_->intentCls,
        e->GetMethodID(impl_->intentCls, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V"),
        action, uri);
    if (!check_exc(e, "new Intent(settings)") && intent) {
        e->CallVoidMethod(act, e->GetMethodID(actCls, "startActivity", "(Landroid/content/Intent;)V"),
                          intent);
        check_exc(e, "startActivity(settings)");
        e->DeleteLocalRef(intent);
    }
    e->DeleteLocalRef(action);
    if (uri) e->DeleteLocalRef(uri);
    e->DeleteLocalRef(us);
    e->DeleteLocalRef(uriCls);
    e->DeleteLocalRef(pkg);
    e->DeleteLocalRef(actCls);
}

bool AlarmScheduler::schedule(int64_t atMs) {
    JNIEnv* e = impl_->env();
    if (!e || !impl_->init(e)) return false;
    jobject am = impl_->alarmManager(e);
    if (!am) return false;
    bool ok = false;
    jobject opIntent = impl_->fireIntent(e, atMs);
    jobject showIntent = impl_->mainIntent(e);
    jobject op = opIntent ? impl_->pendingBroadcast(e, kOpRequestCode, opIntent,
                                                    kFlagUpdateCurrent | kFlagImmutable) : nullptr;
    jobject show = showIntent ? impl_->pendingActivity(e, kShowRequestCode, showIntent,
                                                       kFlagUpdateCurrent | kFlagImmutable) : nullptr;
    if (op && show) {
        jobject info = e->NewObject(impl_->infoCls,
            e->GetMethodID(impl_->infoCls, "<init>", "(JLandroid/app/PendingIntent;)V"),
            (jlong)atMs, show);
        if (!check_exc(e, "new AlarmClockInfo") && info) {
            e->CallVoidMethod(am, e->GetMethodID(impl_->amCls, "setAlarmClock",
                "(Landroid/app/AlarmManager$AlarmClockInfo;Landroid/app/PendingIntent;)V"), info, op);
            // A SecurityException here means exact alarms are not permitted (API 31/32
            // revoked); check_exc logs and clears it and the caller shows the banner.
            ok = !check_exc(e, "setAlarmClock");
            e->DeleteLocalRef(info);
        }
    }
    if (op) e->DeleteLocalRef(op);
    if (show) e->DeleteLocalRef(show);
    if (opIntent) e->DeleteLocalRef(opIntent);
    if (showIntent) e->DeleteLocalRef(showIntent);
    e->DeleteLocalRef(am);
    if (ok) LOGI("setAlarmClock at %lld", (long long)atMs);
    return ok;
}

void AlarmScheduler::cancel() {
    JNIEnv* e = impl_->env();
    if (!e || !impl_->init(e)) return;
    jobject am = impl_->alarmManager(e);
    if (!am) return;
    jobject intent = impl_->fireIntent(e, -1);
    // NO_CREATE: only find the existing PendingIntent (null if none was ever armed).
    jobject op = intent ? impl_->pendingBroadcast(e, kOpRequestCode, intent,
                                                  kFlagNoCreate | kFlagImmutable) : nullptr;
    if (op) {
        e->CallVoidMethod(am, e->GetMethodID(impl_->amCls, "cancel", "(Landroid/app/PendingIntent;)V"), op);
        check_exc(e, "AlarmManager.cancel");
        e->CallVoidMethod(op, e->GetMethodID(impl_->piCls, "cancel", "()V"));
        check_exc(e, "PendingIntent.cancel");
        e->DeleteLocalRef(op);
        LOGI("alarm cancelled");
    }
    if (intent) e->DeleteLocalRef(intent);
    e->DeleteLocalRef(am);
}

bool AlarmScheduler::scheduleSpeak(int64_t atMs) {
    JNIEnv* e = impl_->env();
    if (!e || !impl_->init(e)) return false;
    jobject am = impl_->alarmManager(e);
    if (!am) return false;
    bool ok = false;
    jobject intent = impl_->fireIntent(e, atMs, kSpeakAction);
    jobject op = intent ? impl_->pendingBroadcast(e, kSpeakRequestCode, intent,
                                                  kFlagUpdateCurrent | kFlagImmutable) : nullptr;
    if (op) {
        // AlarmManager.RTC_WAKEUP = 0.
        e->CallVoidMethod(am, e->GetMethodID(impl_->amCls, "setExactAndAllowWhileIdle",
            "(IJLandroid/app/PendingIntent;)V"), (jint)0, (jlong)atMs, op);
        ok = !check_exc(e, "setExactAndAllowWhileIdle");
        e->DeleteLocalRef(op);
    }
    if (intent) e->DeleteLocalRef(intent);
    e->DeleteLocalRef(am);
    if (ok) LOGI("speak alarm at %lld", (long long)atMs);
    return ok;
}

void AlarmScheduler::cancelSpeak() {
    JNIEnv* e = impl_->env();
    if (!e || !impl_->init(e)) return;
    jobject am = impl_->alarmManager(e);
    if (!am) return;
    jobject intent = impl_->fireIntent(e, -1, kSpeakAction);
    jobject op = intent ? impl_->pendingBroadcast(e, kSpeakRequestCode, intent,
                                                  kFlagNoCreate | kFlagImmutable) : nullptr;
    if (op) {
        e->CallVoidMethod(am, e->GetMethodID(impl_->amCls, "cancel", "(Landroid/app/PendingIntent;)V"), op);
        check_exc(e, "AlarmManager.cancel(speak)");
        e->CallVoidMethod(op, e->GetMethodID(impl_->piCls, "cancel", "()V"));
        check_exc(e, "PendingIntent.cancel(speak)");
        e->DeleteLocalRef(op);
        LOGI("speak alarm cancelled");
    }
    if (intent) e->DeleteLocalRef(intent);
    e->DeleteLocalRef(am);
}
