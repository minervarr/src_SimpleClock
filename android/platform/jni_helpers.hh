#pragma once
// Small JNI helpers shared by alarm_scheduler.cc and intent_bridge.cc.
// Internal to platform/android (CLAUDE.md rule 2): never included from gui/.
#include <android_native_app_glue.h>
#include <jni.h>

#include <string>

#include "jni_util.hh"   // vce::platform::jni::env_for / check_exc

namespace jh {

// Load a class through the ACTIVITY's class loader. FindClass on a native thread
// uses the system loader and cannot see app classes (CLAUDE.md rule 3).
// Returns a GLOBAL ref (or nullptr); the caller owns it.
jclass loadClassGlobal(JNIEnv* env, jobject activity, const char* dottedName);

// A local jstring for an ASCII string (intent keys, digits, package names).
// User-visible text must go through utf16_utf8.hh instead.
jstring ascii(JNIEnv* env, const std::string& s);

}  // namespace jh
