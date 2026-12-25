#include "jni_helpers.hh"

using vce::platform::jni::check_exc;

namespace jh {

jclass loadClassGlobal(JNIEnv* env, jobject activity, const char* dottedName) {
    jclass actCls = env->GetObjectClass(activity);
    jmethodID getLoader = env->GetMethodID(actCls, "getClassLoader", "()Ljava/lang/ClassLoader;");
    if (check_exc(env, "getClassLoader id")) { env->DeleteLocalRef(actCls); return nullptr; }
    jobject loader = env->CallObjectMethod(activity, getLoader);
    if (check_exc(env, "getClassLoader") || !loader) { env->DeleteLocalRef(actCls); return nullptr; }
    jclass ldrCls = env->FindClass("java/lang/ClassLoader");
    if (check_exc(env, "FindClass ClassLoader")) {
        env->DeleteLocalRef(loader); env->DeleteLocalRef(actCls);
        return nullptr;
    }
    jmethodID loadClass =
        env->GetMethodID(ldrCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    check_exc(env, "loadClass id");
    jstring name = env->NewStringUTF(dottedName);
    check_exc(env, "NewStringUTF class name");
    jobject cls = env->CallObjectMethod(loader, loadClass, name);
    jclass global = nullptr;
    if (!check_exc(env, dottedName) && cls) global = (jclass)env->NewGlobalRef(cls);
    if (cls) env->DeleteLocalRef(cls);
    env->DeleteLocalRef(name);
    env->DeleteLocalRef(ldrCls);
    env->DeleteLocalRef(loader);
    env->DeleteLocalRef(actCls);
    return global;
}

jstring ascii(JNIEnv* env, const std::string& s) {
    jstring j = env->NewStringUTF(s.c_str());
    check_exc(env, "NewStringUTF");
    return j;
}

}  // namespace jh
