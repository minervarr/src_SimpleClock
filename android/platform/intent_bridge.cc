#include "intent_bridge.hh"

#include <android/api-level.h>
#include <android/log.h>

#include <cstdlib>
#include <string>

#include "jni_helpers.hh"

#define LOG_TAG "IntentBridge"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

using vce::platform::jni::check_exc;
using vce::platform::jni::env_for;

IntentBridge::IntentBridge(void* nativeApp) : app_(nativeApp) {}

std::optional<int64_t> IntentBridge::takeFireExtra() {
    auto* app = static_cast<android_app*>(app_);
    JNIEnv* e = app ? env_for(app) : nullptr;
    if (!e) return std::nullopt;
    jobject act = app->activity->clazz;
    jclass actCls = e->GetObjectClass(act);
    jobject intent = e->CallObjectMethod(
        act, e->GetMethodID(actCls, "getIntent", "()Landroid/content/Intent;"));
    if (check_exc(e, "getIntent") || !intent) {
        e->DeleteLocalRef(actCls);
        return std::nullopt;
    }
    jclass intentCls = e->GetObjectClass(intent);
    jstring key = jh::ascii(e, "clock_fire");
    jstring val = (jstring)e->CallObjectMethod(intent,
        e->GetMethodID(intentCls, "getStringExtra", "(Ljava/lang/String;)Ljava/lang/String;"), key);
    std::optional<int64_t> out;
    if (!check_exc(e, "getStringExtra") && val) {
        // An ASCII digit string we wrote ourselves, so GetStringUTFChars is safe here.
        const char* s = e->GetStringUTFChars(val, nullptr);
        if (s) {
            char* end = nullptr;
            long long v = std::strtoll(s, &end, 10);
            if (end && end != s && *end == '\0') out = (int64_t)v;
            LOGI("fire extra: %s", s);
            e->ReleaseStringUTFChars(val, s);
        }
        e->CallVoidMethod(intent,
            e->GetMethodID(intentCls, "removeExtra", "(Ljava/lang/String;)V"), key);
        check_exc(e, "removeExtra");
        e->DeleteLocalRef(val);
    }
    e->DeleteLocalRef(key);
    e->DeleteLocalRef(intentCls);
    e->DeleteLocalRef(intent);
    e->DeleteLocalRef(actCls);
    return out;
}

void IntentBridge::moveTaskToBack() {
    auto* app = static_cast<android_app*>(app_);
    JNIEnv* e = app ? env_for(app) : nullptr;
    if (!e) return;
    jobject act = app->activity->clazz;
    jclass actCls = e->GetObjectClass(act);
    e->CallBooleanMethod(act, e->GetMethodID(actCls, "moveTaskToBack", "(Z)Z"), JNI_TRUE);
    check_exc(e, "moveTaskToBack");
    e->DeleteLocalRef(actCls);
}

void IntentBridge::stopAlarmService() {
    auto* app = static_cast<android_app*>(app_);
    JNIEnv* e = app ? env_for(app) : nullptr;
    if (!e) return;
    jobject act = app->activity->clazz;
    jclass svcCls = jh::loadClassGlobal(e, act, "io.nava.simpleclock.AlarmService");
    jclass intentCls = e->FindClass("android/content/Intent");
    if (check_exc(e, "FindClass Intent") || !svcCls) {
        if (svcCls) e->DeleteGlobalRef(svcCls);
        return;
    }
    jobject intent = e->NewObject(intentCls,
        e->GetMethodID(intentCls, "<init>", "(Landroid/content/Context;Ljava/lang/Class;)V"),
        act, svcCls);
    if (!check_exc(e, "new Intent(AlarmService)") && intent) {
        jclass actCls = e->GetObjectClass(act);
        e->CallBooleanMethod(act,
            e->GetMethodID(actCls, "stopService", "(Landroid/content/Intent;)Z"), intent);
        check_exc(e, "stopService");
        e->DeleteLocalRef(actCls);
        e->DeleteLocalRef(intent);
    }
    e->DeleteLocalRef(intentCls);
    e->DeleteGlobalRef(svcCls);
}

void IntentBridge::requestNotificationPermission() {
    if (android_get_device_api_level() < 33) return;
    auto* app = static_cast<android_app*>(app_);
    JNIEnv* e = app ? env_for(app) : nullptr;
    if (!e) return;
    jobject act = app->activity->clazz;
    jclass actCls = e->GetObjectClass(act);
    jstring perm = jh::ascii(e, "android.permission.POST_NOTIFICATIONS");
    const jint granted = e->CallIntMethod(act,
        e->GetMethodID(actCls, "checkSelfPermission", "(Ljava/lang/String;)I"), perm);
    if (!check_exc(e, "checkSelfPermission") && granted != 0) {
        jclass strCls = e->FindClass("java/lang/String");
        jobjectArray arr = e->NewObjectArray(1, strCls, perm);
        e->CallVoidMethod(act,
            e->GetMethodID(actCls, "requestPermissions", "([Ljava/lang/String;I)V"), arr, 1);
        check_exc(e, "requestPermissions");
        LOGI("asked for POST_NOTIFICATIONS");
        e->DeleteLocalRef(arr);
        e->DeleteLocalRef(strCls);
    }
    e->DeleteLocalRef(perm);
    e->DeleteLocalRef(actCls);
}

void IntentBridge::startSpeakService() {
    auto* app = static_cast<android_app*>(app_);
    JNIEnv* e = app ? env_for(app) : nullptr;
    if (!e) return;
    jobject act = app->activity->clazz;
    jclass svcCls = jh::loadClassGlobal(e, act, "io.nava.simpleclock.AlarmService");
    jclass intentCls = e->FindClass("android/content/Intent");
    if (check_exc(e, "FindClass Intent") || !svcCls) {
        if (svcCls) e->DeleteGlobalRef(svcCls);
        return;
    }
    jobject intent = e->NewObject(intentCls,
        e->GetMethodID(intentCls, "<init>", "(Landroid/content/Context;Ljava/lang/Class;)V"),
        act, svcCls);
    if (!check_exc(e, "new Intent(AlarmService)") && intent) {
        jstring k = jh::ascii(e, "clock_speak");
        jstring v = jh::ascii(e, "keep");
        jobject r = e->CallObjectMethod(intent, e->GetMethodID(intentCls, "putExtra",
            "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;"), k, v);
        check_exc(e, "putExtra(speak)");
        if (r) e->DeleteLocalRef(r);
        jclass actCls = e->GetObjectClass(act);
        jobject cn = e->CallObjectMethod(act, e->GetMethodID(actCls, "startForegroundService",
            "(Landroid/content/Intent;)Landroid/content/ComponentName;"), intent);
        check_exc(e, "startForegroundService(speak)");
        if (cn) e->DeleteLocalRef(cn);
        e->DeleteLocalRef(actCls);
        e->DeleteLocalRef(k);
        e->DeleteLocalRef(v);
        e->DeleteLocalRef(intent);
    }
    e->DeleteLocalRef(intentCls);
    e->DeleteGlobalRef(svcCls);
}

void IntentBridge::requestIgnoreBatteryOptimizations() {
    auto* app = static_cast<android_app*>(app_);
    JNIEnv* e = app ? env_for(app) : nullptr;
    if (!e) return;
    jobject act = app->activity->clazz;
    jclass actCls = e->GetObjectClass(act);
    jstring pkg = (jstring)e->CallObjectMethod(
        act, e->GetMethodID(actCls, "getPackageName", "()Ljava/lang/String;"));
    if (check_exc(e, "getPackageName") || !pkg) { e->DeleteLocalRef(actCls); return; }
    const char* p = e->GetStringUTFChars(pkg, nullptr);
    const std::string uriStr = std::string("package:") + (p ? p : "");
    if (p) e->ReleaseStringUTFChars(pkg, p);
    jclass uriCls = e->FindClass("android/net/Uri");
    jclass intentCls = e->FindClass("android/content/Intent");
    if (!check_exc(e, "FindClass Uri/Intent") && uriCls && intentCls) {
        jstring us = jh::ascii(e, uriStr);
        jobject uri = e->CallStaticObjectMethod(uriCls,
            e->GetStaticMethodID(uriCls, "parse", "(Ljava/lang/String;)Landroid/net/Uri;"), us);
        check_exc(e, "Uri.parse");
        jstring action = jh::ascii(e, "android.settings.REQUEST_IGNORE_BATTERY_OPTIMIZATIONS");
        jobject intent = e->NewObject(intentCls,
            e->GetMethodID(intentCls, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V"),
            action, uri);
        if (!check_exc(e, "new Intent(battery)") && intent) {
            e->CallVoidMethod(act, e->GetMethodID(actCls, "startActivity",
                "(Landroid/content/Intent;)V"), intent);
            check_exc(e, "startActivity(battery)");
            e->DeleteLocalRef(intent);
        }
        e->DeleteLocalRef(action);
        if (uri) e->DeleteLocalRef(uri);
        e->DeleteLocalRef(us);
    }
    if (uriCls) e->DeleteLocalRef(uriCls);
    if (intentCls) e->DeleteLocalRef(intentCls);
    e->DeleteLocalRef(pkg);
    e->DeleteLocalRef(actCls);
}
